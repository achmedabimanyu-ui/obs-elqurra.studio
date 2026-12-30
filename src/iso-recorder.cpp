#include "iso-recorder.hpp"
#include <obs-module.h>
#include <util/platform.h>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QStorageInfo>
#include <algorithm>

static constexpr qint64 GB = 1024LL * 1024 * 1024;
static constexpr qint64 EMERGENCY_FREE = GB / 2;
static constexpr int FORCE_STOP_MS = 10000;

static QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

struct IsoRecorder::Item {
	quint64 id = 0;
	IsoRecorder *owner = nullptr;
	QString uuid, name, path;
	IsoInfo info;

	OBSSource source;
	obs_scene_t *scene = nullptr;
	obs_view_t *view = nullptr;
	video_t *video = nullptr;
	obs_encoder_t *venc = nullptr;
	obs_encoder_t *aenc = nullptr;
	obs_output_t *output = nullptr;

	~Item() { release(); }

	/* Urutan penting: output dulu, lalu encoder, baru mix video-nya. */
	void release()
	{
		if (output) {
			signal_handler_disconnect(obs_output_get_signal_handler(output), "stop", onStop, this);
			if (obs_output_active(output))
				obs_output_force_stop(output);
			obs_output_release(output);
			output = nullptr;
		}
		obs_encoder_release(venc);
		obs_encoder_release(aenc);
		venc = aenc = nullptr;
		if (view) {
			obs_view_set_source(view, 0, nullptr);
			obs_view_remove(view);
			obs_view_destroy(view);
			view = nullptr;
			video = nullptr;
		}
		obs_scene_release(scene);
		scene = nullptr;
		if (source)
			obs_source_dec_active(source);
		source = nullptr;
	}

	void readStats()
	{
		if (output)
			info.bytes = obs_output_get_total_bytes(output);
		if (video)
			info.skippedFrames = video_output_get_skipped_frames(video);
	}
};

IsoRecorder::IsoRecorder(QObject *parent) : QObject(parent)
{
	diskTimer.setInterval(2000);
	connect(&diskTimer, &QTimer::timeout, this, &IsoRecorder::checkDisk);

	/* Output yang tidak pernah menerima paket tidak bisa berhenti sendiri. */
	forceTimer.setSingleShot(true);
	forceTimer.setInterval(FORCE_STOP_MS);
	connect(&forceTimer, &QTimer::timeout, this, [this] {
		for (auto &item : items) {
			if (item->output)
				obs_output_force_stop(item->output);
		}
	});
}

IsoRecorder::~IsoRecorder()
{
	stopSync();
}

/* ---- encoder ---- */

std::vector<EncoderChoice> IsoRecorder::encoders()
{
	/* Urut prioritas: hardware dulu, x264 terakhir. Satu saja per merek. */
	static const std::vector<std::vector<const char *>> families = {
		{"obs_nvenc_h264_tex", "jim_nvenc", "ffmpeg_nvenc"},
		{"obs_qsv11_v2", "obs_qsv11"},
		{"h264_texture_amf"},
		{"com.apple.videotoolbox.videoencoder.ave.avc", "com.apple.videotoolbox.videoencoder.h264.gva"},
		{"ffmpeg_vaapi_tex", "ffmpeg_vaapi"},
		{"obs_x264"},
	};
	QStringList available;
	const char *id;
	for (size_t i = 0; obs_enum_encoder_types(i, &id); i++)
		available << id;

	std::vector<EncoderChoice> out;
	for (const auto &family : families) {
		for (const char *candidate : family) {
			if (!available.contains(candidate))
				continue;
			out.push_back({candidate, QString::fromUtf8(obs_encoder_get_display_name(candidate))});
			break;
		}
	}
	return out;
}

static OBSDataAutoRelease encoderSettings(const QString &id, const QString &quality, const obs_video_info &ovi)
{
	const int q = quality == "high" ? 17 : quality == "small" ? 26 : 21;
	OBSDataAutoRelease s = obs_data_create();
	obs_data_set_int(s, "keyint_sec", 1); /* keyframe rapat = enak digeser di editor */
	if (id == "obs_x264") {
		obs_data_set_string(s, "rate_control", "CRF");
		obs_data_set_int(s, "crf", q);
		obs_data_set_string(s, "preset", "superfast");
	} else if (id.startsWith("com.apple.")) {
#ifdef __aarch64__
		obs_data_set_string(s, "rate_control", "CRF");
		obs_data_set_int(s, "quality", quality == "high" ? 75 : quality == "small" ? 45 : 60);
#else
		/* Mac Intel tidak punya mode kualitas tetap, jadi bitrate dihitung dari ukuran gambar. */
		const double bits = quality == "high" ? 0.32 : quality == "small" ? 0.1 : 0.19;
		obs_data_set_string(s, "rate_control", "ABR");
		obs_data_set_int(s, "bitrate", (long long)(bits * ovi.output_width * ovi.output_height * ovi.fps_num /
							   std::max(1u, ovi.fps_den) / 1000));
#endif
	} else {
		obs_data_set_string(s, "rate_control", "CQP");
		for (const char *key : {"cqp", "qp", "qpi", "qpp", "qpb"})
			obs_data_set_int(s, key, q);
		if (id == "h264_texture_amf")
			obs_data_set_string(s, "preset", "speed");
	}
	(void)ovi;
	return s;
}

/* ---- mulai ---- */

qint64 IsoRecorder::freeBytes(const QString &folder)
{
	QDir dir(folder);
	while (!dir.exists()) {
		const QString parent = QFileInfo(dir.absolutePath()).path();
		if (parent == dir.absolutePath())
			return -1;
		dir.setPath(parent);
	}
	const QStorageInfo info(dir.absolutePath());
	return info.isValid() ? info.bytesAvailable() : -1;
}

static QString makePath(const QString &folder, const QString &stamp, const QString &name)
{
	QString safe = name;
	safe.replace(QRegularExpression("[\\\\/:*?\"<>|\\x00-\\x1f]"), "_");
	safe = safe.trimmed().left(80);
	while (safe.endsWith('.') || safe.endsWith(' '))
		safe.chop(1);
	if (safe.isEmpty())
		safe = "Source";
	const QString base = QDir(folder).filePath(stamp + "_" + safe);
	QString path = base + ".mkv";
	for (int n = 2; QFile::exists(path); n++)
		path = QString("%1 (%2).mkv").arg(base).arg(n);
	return path;
}

bool IsoRecorder::build(Item &item, const Settings &settings, const QString &encoderId, const QString &path)
{
	struct obs_video_info ovi;
	if (!obs_get_video_info(&ovi)) {
		item.info.error = T("Error.Video");
		return false;
	}

	/* Rekam di resolusi asli source; kalau belum ada gambar, ikut kanvas. */
	uint32_t w = obs_source_get_width(item.source) & ~1u;
	uint32_t h = obs_source_get_height(item.source) & ~1u;
	if (w < 64 || h < 64 || w > 4096 || h > 4096) {
		w = ovi.base_width & ~1u;
		h = ovi.base_height & ~1u;
	}
	ovi.base_width = ovi.output_width = w;
	ovi.base_height = ovi.output_height = h;
	ovi.output_format = VIDEO_FORMAT_NV12;
	if (ovi.colorspace != VIDEO_CS_601)
		ovi.colorspace = VIDEO_CS_709;
	ovi.range = VIDEO_RANGE_PARTIAL;

	const QByteArray label = ("El Qurra ISO " + item.name).toUtf8();

	/* Scene privat menjaga gambar tetap pas walau resolusi kamera berubah di tengah jalan. */
	item.scene = obs_scene_create_private(label.constData());
	obs_sceneitem_t *si = obs_scene_add(item.scene, item.source);
	if (!si) {
		item.info.error = T("Error.Source");
		return false;
	}
	struct vec2 bounds, pos;
	vec2_set(&bounds, (float)w, (float)h);
	vec2_zero(&pos);
	obs_sceneitem_set_alignment(si, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	obs_sceneitem_set_pos(si, &pos);
	obs_sceneitem_set_bounds_type(si, OBS_BOUNDS_SCALE_INNER);
	obs_sceneitem_set_bounds_alignment(si, OBS_ALIGN_CENTER);
	obs_sceneitem_set_bounds(si, &bounds);

	item.view = obs_view_create();
	obs_view_set_source(item.view, 0, obs_scene_get_source(item.scene));
	item.video = obs_view_add2(item.view, &ovi);
	if (!item.video) {
		item.info.error = T("Error.Video");
		return false;
	}

	OBSDataAutoRelease vs = encoderSettings(encoderId, settings.quality, ovi);
	item.venc = obs_video_encoder_create(encoderId.toUtf8().constData(), label.constData(), vs, nullptr);
	OBSDataAutoRelease as = obs_data_create();
	obs_data_set_int(as, "bitrate", 192);
	item.aenc = obs_audio_encoder_create("ffmpeg_aac", label.constData(), as, 0, nullptr);
	OBSDataAutoRelease os = obs_data_create();
	obs_data_set_string(os, "path", path.toUtf8().constData());
	item.output = obs_output_create("ffmpeg_muxer", label.constData(), os, nullptr);
	if (!item.venc || !item.aenc || !item.output) {
		item.info.error = T("Error.Encoder");
		return false;
	}
	obs_encoder_set_video(item.venc, item.video);
	obs_encoder_set_audio(item.aenc, guide.audio());
	obs_output_set_video_encoder(item.output, item.venc);
	obs_output_set_audio_encoder(item.output, item.aenc, 0);
	signal_handler_connect(obs_output_get_signal_handler(item.output), "stop", onStop, &item);

	if (!obs_output_start(item.output)) {
		const char *err = obs_output_get_last_error(item.output);
		item.info.error = err && *err ? QString::fromUtf8(err) : T("Error.Encoder");
		return false;
	}
	item.info.encoder = encoderId;
	return true;
}

bool IsoRecorder::start(const Settings &settings, QString &error)
{
	if (running)
		return false;
	items.clear();

	if (settings.folder.isEmpty() || !QDir().mkpath(settings.folder)) {
		error = T("Error.Folder");
		return false;
	}
	const qint64 free = freeBytes(settings.folder);
	if (free >= 0 && free < settings.minFreeGB * GB) {
		error = T("Error.Disk").arg(QString::number((double)free / GB, 'f', 1)).arg(settings.minFreeGB);
		return false;
	}
	if (!guide.open(settings.guide.toStdString())) {
		error = T("Error.Guide");
		return false;
	}

	const auto choices = encoders();
	QString encoderId = settings.encoder;
	if (std::none_of(choices.begin(), choices.end(), [&](const auto &c) { return c.id == encoderId; }))
		encoderId = choices.empty() ? QString("obs_x264") : choices.front().id;

	folder = settings.folder;
	const QString stamp = QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss");
	int started = 0;
	for (const QString &uuid : settings.isoSources) {
		OBSSourceAutoRelease source = obs_get_source_by_uuid(uuid.toUtf8().constData());
		if (!source)
			continue;

		auto item = std::make_unique<Item>();
		item->owner = this;
		item->uuid = uuid;
		item->name = QString::fromUtf8(obs_source_get_name(source));
		item->path = makePath(folder, stamp, item->name);

		bool ok = false;
		for (const QString &enc : QStringList{encoderId, "obs_x264"}) {
			item->id = nextId++;
			item->source = source.Get();
			obs_source_inc_active(source); /* supaya media ikut diputar walau tidak di Program */
			ok = build(*item, settings, enc, item->path);
			if (ok) {
				item->info.fellBack = enc != encoderId;
				break;
			}
			blog(LOG_WARNING, "[el-qurra-studio] '%s' failed with %s: %s", item->name.toUtf8().constData(),
			     enc.toUtf8().constData(), item->info.error.toUtf8().constData());
			item->release();
			if (enc == "obs_x264")
				break;
		}
		if (ok) {
			item->info.error.clear();
			item->info.status = IsoStatus::Recording;
			started++;
		} else {
			item->info.status = IsoStatus::Error;
			error = item->name + ": " + item->info.error;
		}
		items.push_back(std::move(item));
	}

	if (!started) {
		guide.close();
		if (error.isEmpty())
			error = T("Error.NoSource");
		emit changed();
		return false;
	}

	guide.openGate();
	running = true;
	stopRequested = false;
	clock.start();
	diskTimer.start();
	blog(LOG_INFO, "[el-qurra-studio] recording %d ISO file(s) to %s", started, folder.toUtf8().constData());
	emit changed();
	return true;
}

/* ---- berhenti ---- */

void IsoRecorder::onStop(void *param, calldata_t *cd)
{
	/* Dipanggil dari thread output; pindahkan ke UI thread. */
	auto *item = static_cast<Item *>(param);
	const int code = (int)calldata_int(cd, "code");
	const char *err = calldata_string(cd, "last_error");
	QMetaObject::invokeMethod(item->owner, "handleStop", Qt::QueuedConnection, Q_ARG(quint64, item->id),
				  Q_ARG(int, code), Q_ARG(QString, QString::fromUtf8(err ? err : "")));
}

void IsoRecorder::handleStop(quint64 id, int code, const QString &err)
{
	auto it = std::find_if(items.begin(), items.end(), [id](const auto &i) { return i->id == id; });
	if (it == items.end() || !(*it)->output)
		return;
	Item &item = **it;
	item.readStats();
	item.release();

	if (code == OBS_OUTPUT_SUCCESS && item.info.error.isEmpty()) {
		item.info.status = IsoStatus::Standby;
	} else {
		item.info.status = IsoStatus::Error;
		if (code == OBS_OUTPUT_NO_SPACE)
			item.info.error = T("Error.DiskFull");
		else if (item.info.error.isEmpty())
			item.info.error = err.isEmpty() ? T("Error.Stopped") : err;
	}
	blog(LOG_INFO, "[el-qurra-studio] '%s' closed, code %d, %llu bytes", item.name.toUtf8().constData(), code,
	     (unsigned long long)item.info.bytes);
	finishIfDone();
	emit changed();
}

void IsoRecorder::finishIfDone()
{
	if (!running || std::any_of(items.begin(), items.end(), [](const auto &i) { return i->output != nullptr; }))
		return;
	running = stopRequested = false;
	diskTimer.stop();
	forceTimer.stop();
	guide.close();
	int saved = 0;
	QStringList problems;
	for (const auto &item : items) {
		if (item->info.error.isEmpty())
			saved++;
		else
			problems << item->name + ": " + item->info.error;
	}
	emit finished(saved, problems);
}

void IsoRecorder::stop()
{
	if (!running || stopRequested)
		return;
	stopRequested = true;
	blog(LOG_INFO, "[el-qurra-studio] stopping after %lld ms", (long long)clock.elapsed());
	for (auto &item : items) {
		if (!item->output)
			continue;
		item->info.status = IsoStatus::Saving;
		obs_output_stop(item->output);
	}
	forceTimer.start();
	emit changed();
}

void IsoRecorder::stopSync()
{
	if (!running)
		return;
	stop();
	for (int waited = 0; waited < FORCE_STOP_MS / 2; waited += 10) {
		if (std::none_of(items.begin(), items.end(),
				 [](const auto &i) { return i->output && obs_output_active(i->output); }))
			break;
		os_sleep_ms(10);
	}
	for (auto &item : items) {
		item->readStats();
		item->release();
		if (item->info.status == IsoStatus::Saving)
			item->info.status = IsoStatus::Standby;
	}
	finishIfDone();
	emit changed();
}

void IsoRecorder::sourceRemoved(const QString &uuid)
{
	for (auto &item : items) {
		if (item->uuid == uuid && item->output && item->info.status == IsoStatus::Recording) {
			item->info.error = T("Error.Removed");
			item->info.status = IsoStatus::Saving;
			obs_output_stop(item->output);
			emit changed();
		}
	}
}

void IsoRecorder::checkDisk()
{
	const qint64 free = freeBytes(folder);
	if (free >= 0 && free < EMERGENCY_FREE && !stopRequested) {
		blog(LOG_WARNING, "[el-qurra-studio] disk almost full, stopping");
		emit diskFull();
		stop();
	}
}

IsoInfo IsoRecorder::info(const QString &uuid) const
{
	for (const auto &item : items) {
		if (item->uuid == uuid) {
			item->readStats();
			return item->info;
		}
	}
	return {};
}

void IsoRecorder::clearErrors()
{
	if (!running)
		items.clear();
}
