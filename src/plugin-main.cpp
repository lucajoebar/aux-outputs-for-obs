#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/base.h>
#include <QPointer>

#include "aux_dock.hpp"

OBS_DECLARE_MODULE()

MODULE_EXPORT const char *obs_module_name(void)
{
	return "Aux Outputs";
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return "Uscite video aux indipendenti, una per monitor disponibile";
}

static QPointer<AuxDock> g_dock;

static void on_frontend_event(enum obs_frontend_event ev, void *)
{
	if (!g_dock)
		return;
	switch (ev) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		g_dock->RebuildBars();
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
	case OBS_FRONTEND_EVENT_EXIT:
		// i display vanno distrutti prima che OBS chiuda il grafico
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
	if (saving)
		g_dock->Save(data);
	else
		g_dock->Load(data);
}

bool obs_module_load(void)
{
	blog(LOG_INFO, "[obs-aux-outputs] caricato");
	return true;
}

MODULE_EXPORT void obs_module_post_load(void)
{
	auto *dock = new AuxDock();
	g_dock = dock;
	if (!obs_frontend_add_dock_by_id("aux-outputs", "Aux Outputs", dock)) {
		blog(LOG_WARNING, "[obs-aux-outputs] impossibile aggiungere il dock");
		delete dock;
		return;
	}
	obs_frontend_add_event_callback(on_frontend_event, nullptr);
	obs_frontend_add_save_callback(on_save_load, nullptr);
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(on_frontend_event, nullptr);
	obs_frontend_remove_save_callback(on_save_load, nullptr);
}
