#include <obs-module.h>
#include "plugin-support.h"
#include <obs-frontend-api.h>
#include <util/base.h>
#include <QPointer>
#include <QTimer>

#include "aux_dock.hpp"
#include "aux_hotkeys.hpp"
#include "aux_websocket.hpp"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("aux-outputs-for-obs", "en-US")

MODULE_EXPORT const char *obs_module_name(void)
{
	return obs_module_text("AuxOutputs.Module.Name");
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return obs_module_text("AuxOutputs.Module.Description");
}

static QPointer<AuxDock> g_dock;

static void on_frontend_event(enum obs_frontend_event ev, void *)
{
	if (!g_dock)
		return;
	switch (ev) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		g_dock->RebuildBars();
		// Solo per le prove dell'interfaccia
		if (qEnvironmentVariableIsSet("AUX_UI_SNAPSHOT_DIR")) {
			QPointer<AuxDock> d = g_dock;
			QTimer::singleShot(3000, d, [d]() {
				if (d)
					d->DebugSnapshots(qEnvironmentVariable("AUX_UI_SNAPSHOT_DIR"));
			});
		}
		break;
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
		g_dock->RefreshSources();
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_TRANSITION_CHANGED:
	case OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_ENABLED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_DISABLED:
		g_dock->UpdateProgramPreview();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
		g_dock->ShutdownAll();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		// niente richieste remote in chiusura; i display vanno distrutti
		// prima che OBS chiuda il grafico
		AuxWebSocketApi::Deactivate();
		AuxHotkeys::Save();
		g_dock->ShutdownAll();
		break;
	default:
		break;
	}
}

static void on_save_load(obs_data_t *data, bool saving, void *)
{
	if (!g_dock)
		return;
	if (saving) {
		g_dock->Save(data);
		AuxHotkeys::Save(); // le combinazioni sono globali, ma si salvano insieme al resto
	} else {
		g_dock->Load(data);
	}
}

bool obs_module_load(void)
{
	obs_log(LOG_INFO, "caricato (versione %s)", PLUGIN_VERSION);
	return true;
}

MODULE_EXPORT void obs_module_post_load(void)
{
	auto *dock = new AuxDock();
	g_dock = dock;
	if (!obs_frontend_add_dock_by_id("aux-outputs", obs_module_text("AuxOutputs.Dock.Title"), dock)) {
		obs_log(LOG_WARNING, "impossibile aggiungere il dock");
		delete dock;
		return;
	}
	obs_frontend_add_event_callback(on_frontend_event, nullptr);
	obs_frontend_add_save_callback(on_save_load, nullptr);
	AuxWebSocketApi::Register(dock);
	AuxHotkeys::Register(dock);
}

void obs_module_unload(void)
{
	AuxWebSocketApi::Deactivate();
	AuxHotkeys::Unregister();
	AuxNet::Unload();
	obs_frontend_remove_event_callback(on_frontend_event, nullptr);
	obs_frontend_remove_save_callback(on_save_load, nullptr);
}
