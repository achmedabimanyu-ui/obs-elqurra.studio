#include "config-manager.hpp"
#include <QDir>
#include <QStandardPaths>

static const char *KEY = "el-qurra-studio";
/* Nama lama. Hanya dibaca, supaya pengaturan yang sudah ada pindah sendiri ke KEY. */
static const char *OLD_KEY = "bibul-studio";

Settings::Settings()
{
	folder = QDir(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)).filePath("El Qurra Studio");
	outputs = QList<OutputCfg>(OUTPUT_DEFAULT);
}

void Settings::save(obs_data_t *root) const
{
	OBSDataAutoRelease d = obs_data_create();
	auto set = [&](const char *k, const QString &v) { obs_data_set_string(d, k, v.toUtf8().constData()); };
	set("folder", folder);
	set("encoder", encoder);
	set("quality", quality);
	set("guide", guide);
	obs_data_set_int(d, "min_free_gb", minFreeGB);

	OBSDataArrayAutoRelease arr = obs_data_array_create();
	for (const QString &uuid : isoSources) {
		OBSDataAutoRelease item = obs_data_create();
		obs_data_set_string(item, "uuid", uuid.toUtf8().constData());
		obs_data_array_push_back(arr, item);
	}
	obs_data_set_array(d, "iso_sources", arr);

	OBSDataArrayAutoRelease outs = obs_data_array_create();
	for (const OutputCfg &o : outputs) {
		OBSDataAutoRelease item = obs_data_create();
		obs_data_set_string(item, "name", o.name.toUtf8().constData());
		obs_data_set_string(item, "scene", o.scene.toUtf8().constData());
		obs_data_set_string(item, "screen", o.screen.toUtf8().constData());
		obs_data_array_push_back(outs, item);
	}
	obs_data_set_array(d, "outputs", outs);

	OBSDataAutoRelease t = obs_data_create();
	OBSDataArrayAutoRelease people = obs_data_array_create();
	for (const TalkerCfg &p : talk.talkers) {
		OBSDataAutoRelease item = obs_data_create();
		obs_data_set_string(item, "mic", p.mic.toUtf8().constData());
		obs_data_set_int(item, "side", p.side);
		obs_data_set_string(item, "scene", p.scene.toUtf8().constData());
		obs_data_array_push_back(people, item);
	}
	obs_data_set_array(t, "talkers", people);
	obs_data_set_string(t, "wide", talk.wideScene.toUtf8().constData());
	obs_data_set_int(t, "hold_ms", talk.holdMs);
	obs_data_set_int(t, "min_shot_ms", talk.minShotMs);
	obs_data_set_obj(d, "talk", t);
	obs_data_set_obj(root, KEY, d);
}

void Settings::load(obs_data_t *root)
{
	isoSources.clear();
	outputs.clear();
	guide = "track:1";
	talk = TalkCfg();

	OBSDataAutoRelease d = obs_data_get_obj(root, obs_data_has_user_value(root, KEY) ? KEY : OLD_KEY);
	if (!d) {
		outputs = QList<OutputCfg>(OUTPUT_DEFAULT);
		return;
	}

	auto get = [&](const char *k, QString &v) {
		const char *s = obs_data_get_string(d, k);
		if (s && *s)
			v = QString::fromUtf8(s);
	};
	get("folder", folder);
	get("encoder", encoder);
	get("quality", quality);
	get("guide", guide);
	if (obs_data_has_user_value(d, "min_free_gb"))
		minFreeGB = qBound(1, (int)obs_data_get_int(d, "min_free_gb"), 500);

	OBSDataArrayAutoRelease arr = obs_data_get_array(d, "iso_sources");
	for (size_t i = 0; arr && i < obs_data_array_count(arr); i++) {
		OBSDataAutoRelease item = obs_data_array_item(arr, i);
		isoSources << QString::fromUtf8(obs_data_get_string(item, "uuid"));
	}

	OBSDataAutoRelease t = obs_data_get_obj(d, "talk");
	if (t) {
		OBSDataArrayAutoRelease people = obs_data_get_array(t, "talkers");
		talk.talkers.clear();
		for (size_t i = 0; people && i < obs_data_array_count(people) && i < TalkCfg::TALKER_MAX; i++) {
			OBSDataAutoRelease item = obs_data_array_item(people, i);
			talk.talkers << TalkerCfg{QString::fromUtf8(obs_data_get_string(item, "mic")),
						  qBound(0, (int)obs_data_get_int(item, "side"), 2),
						  QString::fromUtf8(obs_data_get_string(item, "scene"))};
		}
		while (talk.talkers.size() < TalkCfg::TALKER_MIN)
			talk.talkers << TalkerCfg();
		talk.wideScene = QString::fromUtf8(obs_data_get_string(t, "wide"));
		if (obs_data_has_user_value(t, "hold_ms"))
			talk.holdMs = qBound(200, (int)obs_data_get_int(t, "hold_ms"), 3000);
		if (obs_data_has_user_value(t, "min_shot_ms"))
			talk.minShotMs = qBound(1000, (int)obs_data_get_int(t, "min_shot_ms"), 30000);
	}

	OBSDataArrayAutoRelease outs = obs_data_get_array(d, "outputs");
	for (size_t i = 0; outs && i < obs_data_array_count(outs); i++) {
		OBSDataAutoRelease item = obs_data_array_item(outs, i);
		outputs << OutputCfg{QString::fromUtf8(obs_data_get_string(item, "name")),
				     QString::fromUtf8(obs_data_get_string(item, "scene")),
				     QString::fromUtf8(obs_data_get_string(item, "screen"))};
	}
	if (outputs.isEmpty()) {
		outputs = QList<OutputCfg>(OUTPUT_DEFAULT);
		/* Versi 1.0 hanya punya satu layar: pindahkan ke output pertama. */
		const QString scene = QString::fromUtf8(obs_data_get_string(d, "hdmi_scene"));
		if (!scene.isEmpty())
			outputs[0] = OutputCfg{QString(), scene, QString::fromUtf8(obs_data_get_string(d, "hdmi_screen"))};
	}
	while (outputs.size() > OUTPUT_MAX)
		outputs.removeLast();
}
