#include "remote-control.hpp"
#include "preset-store.hpp"
#include "voice-fx.hpp"
#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/util.hpp>
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>

static QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

static QString uuidOf(obs_source_t *s)
{
	return QString::fromUtf8(s ? obs_source_get_uuid(s) : "");
}

static QString nameOf(obs_source_t *s)
{
	return QString::fromUtf8(s ? obs_source_get_name(s) : "");
}

static OBSSourceAutoRelease byUuid(const QString &uuid)
{
	return obs_get_source_by_uuid(uuid.toUtf8().constData());
}

/* ---- pengukur suara ---- */

RemoteControl::Meter::Meter(obs_source_t *source) : volmeter(obs_volmeter_create(OBS_FADER_LOG))
{
	obs_volmeter_add_callback(
		volmeter,
		[](void *param, const float *, const float peak[MAX_AUDIO_CHANNELS], const float *) {
			float loudest = -120;
			for (int i = 0; i < MAX_AUDIO_CHANNELS; i++)
				if (std::isfinite(peak[i]))
					loudest = std::max(loudest, peak[i]);
			static_cast<Meter *>(param)->db = loudest;
		},
		this);
	obs_volmeter_attach_source(volmeter, source);
}

RemoteControl::Meter::~Meter()
{
	obs_volmeter_destroy(volmeter);
}

/* ---- keadaan ---- */

RemoteControl::RemoteControl(QObject *parent) : QObject(parent)
{
	server.state = [this] { return state(); };
	server.levels = [this] { return levels(); };
	server.act = [this](const QJsonObject &command) { act(command); };
	server.wantFrame = [this](int which) {
		if (which == LiveView::NEXT) {
			OBSSourceAutoRelease next = obs_frontend_get_current_preview_scene();
			if (!next)
				return false; /* Mode Studio mati */
			view.setNext(next);
		}
		view.want(which);
		return true;
	};
	view.ready = [this](int which, const QByteArray &jpeg) { server.pushFrame(which, jpeg); };
	view.ended = [this](int which) { server.clearFrame(which); };
	connect(&server, &RemoteServer::changed, this, [this] {
		if (!server.phones())
			meters.clear();
		if (!server.active()) {
			view.stop();
			for (int i = 0; i < LiveView::COUNT; i++)
				server.clearFrame(i);
		}
	});
}

RemoteControl::~RemoteControl()
{
	server.disconnect(this);
}

static qint64 recordedSeconds()
{
	OBSOutputAutoRelease output = obs_frontend_get_recording_output();
	obs_video_info ovi;
	if (!output || !obs_get_video_info(&ovi) || !ovi.fps_num)
		return 0;
	return (qint64)obs_output_get_total_frames(output) * ovi.fps_den / ovi.fps_num;
}

QByteArray RemoteControl::state()
{
	QJsonObject root;
	root["t"] = "s";

	QJsonArray list;
	struct obs_frontend_source_list scenes = {};
	obs_frontend_get_scenes(&scenes);
	for (size_t i = 0; i < scenes.sources.num; i++)
		list << QJsonObject{{"id", uuidOf(scenes.sources.array[i])}, {"name", nameOf(scenes.sources.array[i])}};
	obs_frontend_source_list_free(&scenes);
	root["scenes"] = list;
	OBSSourceAutoRelease current = obs_frontend_get_current_scene();
	root["scene"] = uuidOf(current);
	OBSSourceAutoRelease next = obs_frontend_get_current_preview_scene(); /* kosong kalau bukan Mode Studio */
	root["studio"] = obs_frontend_preview_program_mode_active();
	root["next"] = uuidOf(next);

	list = {};
	struct obs_frontend_source_list transitions = {};
	obs_frontend_get_transitions(&transitions);
	for (size_t i = 0; i < transitions.sources.num; i++)
		list << nameOf(transitions.sources.array[i]);
	obs_frontend_source_list_free(&transitions);
	root["trans"] = list;
	OBSSourceAutoRelease transition = obs_frontend_get_current_transition();
	root["tran"] = nameOf(transition);

	const bool recording = obs_frontend_recording_active();
	root["obs"] = QJsonObject{{"on", recording}, {"sec", recording ? recordedSeconds() : 0}};

	/* Mic dulu, lalu suara komputer */
	std::vector<OBSSource> found;
	obs_enum_sources(
		[](void *param, obs_source_t *s) {
			const uint32_t flags = obs_source_get_output_flags(s);
			if ((flags & OBS_SOURCE_AUDIO) && !(flags & OBS_SOURCE_COMPOSITE) && !obs_source_removed(s))
				static_cast<std::vector<OBSSource> *>(param)->emplace_back(s);
			return true;
		},
		&found);
	auto isMic = [](obs_source_t *s) { return strstr(obs_source_get_unversioned_id(s), "input") != nullptr; };
	std::sort(found.begin(), found.end(), [&isMic](const OBSSource &a, const OBSSource &b) {
		const bool first = isMic(a), second = isMic(b);
		return first != second ? first : nameOf(a).localeAwareCompare(nameOf(b)) < 0;
	});
	list = {};
	order.clear();
	QMap<QString, std::shared_ptr<Meter>> keep;
	for (const OBSSource &s : found) {
		const QString id = uuidOf(s);
		const Voice::State v = Voice::state(s);
		const VoiceParams &p = v.params;
		order << id;
		keep[id] = meters.contains(id) ? meters[id] : std::make_shared<Meter>(s);
		list << QJsonObject{
			{"id", id},
			{"name", nameOf(s)},
			{"on", obs_source_active(s)},
			{"mute", obs_source_muted(s)},
			/* Skala kubik, sama rasanya dengan fader di Mixer */
			{"vol", std::round(std::cbrt(std::min(obs_source_get_volume(s), 1.0f)) * 1000) / 1000},
			{"preset", v.preset},
			{"edited", !sameParams(p, PresetStore::find(v.preset, p))},
			{"amp_on", p.ampOn > 0.5f},
			{"drive", std::round(p.drive)},
			{"room_on", p.roomOn > 0.5f},
			{"wet", std::round(p.wet)},
			{"decay", std::round(p.decay * 10) / 10}};
	}
	meters = keep;
	root["mics"] = list;

	list = {};
	for (const VoicePreset &p : voicePresets())
		list << QJsonObject{{"id", p.id}, {"name", T(p.name)}};
	const auto mine = PresetStore::all();
	for (auto it = mine.begin(); it != mine.end(); ++it)
		list << QJsonObject{{"id", PresetStore::PREFIX + it.key()}, {"name", it.key()}, {"mine", true}};
	root["presets"] = list;

	if (addPanel)
		addPanel(root);
	return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

QByteArray RemoteControl::levels()
{
	QByteArray line = "{\"t\":\"l\",\"v\":[";
	for (int i = 0; i < order.size(); i++) {
		const auto meter = meters.value(order[i]);
		line += (i ? "," : "") + QByteArray::number(meter ? (int)std::lround(std::max(meter->db.load(), -60.0f)) : -60);
	}
	return line + "]}";
}

/* ---- perintah ---- */

void RemoteControl::act(const QJsonObject &c)
{
	const QString a = c["a"].toString();
	if (a == "scene") {
		OBSSourceAutoRelease s = byUuid(c["id"].toString());
		if (!s || !obs_source_is_scene(s))
			return;
		/* Di Mode Studio, memilih scene hanya menyiapkan. Yang menayangkan adalah "take". */
		if (obs_frontend_preview_program_mode_active())
			obs_frontend_set_current_preview_scene(s);
		else
			obs_frontend_set_current_scene(s);
	} else if (a == "take") {
		if (obs_frontend_preview_program_mode_active())
			obs_frontend_preview_program_trigger_transition();
	} else if (a == "studio") {
		obs_frontend_set_preview_program_mode(c["on"].toBool());
	} else if (a == "trans") {
		struct obs_frontend_source_list transitions = {};
		obs_frontend_get_transitions(&transitions);
		for (size_t i = 0; i < transitions.sources.num; i++)
			if (nameOf(transitions.sources.array[i]) == c["name"].toString()) {
				obs_frontend_set_current_transition(transitions.sources.array[i]);
				break;
			}
		obs_frontend_source_list_free(&transitions);
	} else if (a == "obs") {
		const bool on = c["on"].toBool();
		if (on && !obs_frontend_recording_active())
			obs_frontend_recording_start();
		else if (!on && obs_frontend_recording_active())
			obs_frontend_recording_stop();
	} else if (c.contains("mic")) {
		sound(a, c);
	} else if (doPanel) {
		doPanel(c);
	}
}

void RemoteControl::sound(const QString &a, const QJsonObject &c)
{
	OBSSourceAutoRelease s = byUuid(c["mic"].toString());
	if (!s || !(obs_source_get_output_flags(s) & OBS_SOURCE_AUDIO))
		return;
	if (a == "mute") {
		obs_source_set_muted(s, c["on"].toBool());
		return;
	}
	if (a == "vol") {
		const double x = std::clamp(c["v"].toDouble(1), 0.0, 1.0);
		obs_source_set_volume(s, (float)(x * x * x));
		soundChanged();
		return;
	}
	Voice::State v = Voice::state(s);
	if (a == "preset") {
		const QString id = c["id"].toString();
		if (!PresetStore::exists(id))
			return;
		v.preset = id;
		v.params = PresetStore::find(id, v.params);
	} else if (a == "reset") {
		v.params = PresetStore::find(v.preset, v.params);
	} else if (a == "set") {
		const QString key = c["k"].toString();
		for (const VoiceParam &p : voiceParams())
			if (key == p.key)
				v.params.*p.field = std::clamp((float)c["v"].toDouble(v.params.*p.field), p.min, p.max);
	} else {
		return;
	}
	Voice::apply(s, v);
	soundChanged();
}
