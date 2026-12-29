#include "config-manager.hpp"
#include <QDir>
#include <QStandardPaths>

/* Nama kunci tetap "bibul-studio" supaya pengaturan dari versi 1.0 ikut terbaca. */
static const char *KEY = "bibul-studio";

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
	obs_data_set_obj(root, KEY, d);
}

void Settings::load(obs_data_t *root)
{
	isoSources.clear();
	outputs.clear();
	guide = "track:1";

	OBSDataAutoRelease d = obs_data_get_obj(root, KEY);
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
