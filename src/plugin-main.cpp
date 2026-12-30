#include "control-dock.hpp"
#include "voice-filter.hpp"
#include <obs-frontend-api.h>
#include <obs-module.h>
#include <QMainWindow>
#include <QPointer>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("el-qurra-studio", "en-US")

MODULE_EXPORT const char *obs_module_name(void)
{
	return "El Qurra Studio";
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return obs_module_text("Description");
}

static QPointer<ControlDock> dock;

static void onEvent(enum obs_frontend_event event, void *)
{
	if (dock)
		dock->frontendEvent(event);
}

static void onSave(obs_data_t *data, bool saving, void *)
{
	if (dock)
		dock->saveLoad(data, saving);
}

bool obs_module_load(void)
{
	auto *window = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!window)
		return false;
	registerVoiceFilter([](obs_source_t *source) {
		if (dock)
			dock->openStudio(source);
	});
	dock = new ControlDock(window);
	if (!obs_frontend_add_dock_by_id("el-qurra-studio", "El Qurra Studio", dock)) {
		delete dock;
		blog(LOG_ERROR, "[el-qurra-studio] could not add the dock");
		return false;
	}
	/* Isi panel dibuat setelah dock terpasang. Memasang dock yang sudah penuh membuat Qt
	 * menghitung ulang gaya semua isinya, dan itu menambah beberapa detik saat OBS dibuka. */
	dock->init();
	obs_frontend_add_event_callback(onEvent, nullptr);
	obs_frontend_add_save_callback(onSave, nullptr);
	blog(LOG_INFO, "[el-qurra-studio] version %s loaded", PLUGIN_VERSION);
	return true;
}

/* Callback frontend tidak dilepas di sini: OBS sudah membuangnya sebelum modul
 * di-unload, dan QPointer di atas kosong begitu dock dihapus. */
void obs_module_unload(void) {}
