#include "preset-store.hpp"
#include <obs-module.h>
#include <util/platform.h>
#include <util/util.hpp>

const QString PresetStore::PREFIX = "my:";

void PresetStore::write(obs_data_t *data, const VoiceParams &p)
{
	for (const VoiceParam &info : voiceParams())
		obs_data_set_double(data, info.key, p.*info.field);
}

void PresetStore::read(obs_data_t *data, VoiceParams &p)
{
	for (const VoiceParam &info : voiceParams())
		if (obs_data_has_user_value(data, info.key))
			p.*info.field = std::clamp((float)obs_data_get_double(data, info.key), info.min, info.max);
}

/* Isi file diingat, karena remot HP menanyakannya beberapa kali per detik. */
static QMap<QString, VoiceParams> cache;
static bool cached = false;

static bool store(const QMap<QString, VoiceParams> &list)
{
	cached = false;
	BPtr<char> dir = obs_module_config_path("");
	BPtr<char> file = obs_module_config_path("presets.json");
	if (!dir || !file || os_mkdirs(dir) == MKDIR_ERROR)
		return false;
	OBSDataAutoRelease root = obs_data_create();
	OBSDataArrayAutoRelease arr = obs_data_array_create();
	for (auto it = list.begin(); it != list.end(); ++it) {
		OBSDataAutoRelease item = obs_data_create();
		obs_data_set_string(item, "name", it.key().toUtf8().constData());
		PresetStore::write(item, it.value());
		obs_data_array_push_back(arr, item);
	}
	obs_data_set_array(root, "presets", arr);
	return obs_data_save_json_safe(root, file, "tmp", "bak");
}

QMap<QString, VoiceParams> PresetStore::all()
{
	if (cached)
		return cache;
	QMap<QString, VoiceParams> list;
	BPtr<char> file = obs_module_config_path("presets.json");
	cached = true;
	if (!file || !os_file_exists(file))
		return cache = list;
	OBSDataAutoRelease root = obs_data_create_from_json_file_safe(file, "bak");
	OBSDataArrayAutoRelease arr = obs_data_get_array(root, "presets");
	for (size_t i = 0; arr && i < obs_data_array_count(arr); i++) {
		OBSDataAutoRelease item = obs_data_array_item(arr, i);
		const QString name = QString::fromUtf8(obs_data_get_string(item, "name"));
		if (!name.isEmpty())
			read(item, list[name]);
	}
	return cache = list;
}

bool PresetStore::exists(const QString &id)
{
	return id.startsWith(PREFIX) ? all().contains(id.mid(PREFIX.size())) : builtinPreset(id.toStdString()) != nullptr;
}

VoiceParams PresetStore::find(const QString &id, const VoiceParams &fallback)
{
	if (id.startsWith(PREFIX))
		return all().value(id.mid(PREFIX.size()), fallback);
	const VoicePreset *p = builtinPreset(id.toStdString());
	return p ? p->p : VoiceParams();
}

bool PresetStore::save(const QString &name, const VoiceParams &p)
{
	auto list = all();
	list[name] = p;
	return store(list);
}

bool PresetStore::remove(const QString &name)
{
	auto list = all();
	list.remove(name);
	return store(list);
}
