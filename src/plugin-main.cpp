#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/base.h>
#include <QPointer>

#include "aux_dock.hpp"

#if __has_include(<obs-websocket-api.h>)
#include <obs-websocket-api.h>
#define AUX_HAS_WEBSOCKET_API 1
#else
#define AUX_HAS_WEBSOCKET_API 0
#endif

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-aux-outputs", "en-US")

MODULE_EXPORT const char *obs_module_name(void)
{
	return obs_module_text("AuxOutputs.Module.Name");
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return obs_module_text("AuxOutputs.Module.Description");
}

static QPointer<AuxDock> g_dock;

#if AUX_HAS_WEBSOCKET_API
static obs_websocket_vendor g_vendor = nullptr;

static obs_data_t *aux_output_to_data(const AuxDock::AuxOutputState &output)
{
	obs_data_t *item = obs_data_create();
	obs_data_set_string(item, "key", output.key.toUtf8().constData());
	obs_data_set_string(item, "name", output.name.toUtf8().constData());
	obs_data_set_string(item, "source", output.source.toUtf8().constData());
	obs_data_set_string(item, "sourceLabel", output.sourceLabel.toUtf8().constData());
	obs_data_set_bool(item, "on", output.on);
	obs_data_set_int(item, "scaleMode", output.scaleMode);
	return item;
}

static void aux_emit_output_event(const char *event_name, const std::vector<AuxDock::AuxOutputState> &outputs)
{
	if (!g_vendor)
		return;

	obs_data_t *payload = obs_data_create();
	obs_data_array_t *arr = obs_data_array_create();
	for (const auto &output : outputs) {
		obs_data_t *item = aux_output_to_data(output);
		obs_data_array_push_back(arr, item);
		obs_data_release(item);
	}
	obs_data_set_array(payload, "outputs", arr);
	obs_data_array_release(arr);
	obs_websocket_vendor_emit_event(g_vendor, event_name, payload);
	obs_data_release(payload);
}

static void aux_emit_all_output_event()
{
	if (!g_dock)
		return;
	aux_emit_output_event("AuxOutputsChanged", g_dock->CollectAuxOutputStates());
}

static void aux_get_outputs_request(obs_data_t *request_data, obs_data_t *response_data, void *priv_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(priv_data);

	obs_data_set_bool(response_data, "success", false);
	if (!g_dock) {
		obs_data_set_string(response_data, "error", "Aux dock unavailable");
		return;
	}

	obs_data_array_t *arr = obs_data_array_create();
	for (const auto &output : g_dock->CollectAuxOutputStates()) {
		obs_data_t *item = aux_output_to_data(output);
		obs_data_array_push_back(arr, item);
		obs_data_release(item);
	}
	obs_data_set_array(response_data, "outputs", arr);
	obs_data_array_release(arr);
	obs_data_set_bool(response_data, "success", true);
}

static void aux_set_source_request(obs_data_t *request_data, obs_data_t *response_data, void *priv_data)
{
	UNUSED_PARAMETER(priv_data);
	obs_data_set_bool(response_data, "success", false);
	if (!g_dock) {
		obs_data_set_string(response_data, "error", "Aux dock unavailable");
		return;
	}

	QString key = QString::fromUtf8(obs_data_get_string(request_data, "screenKey"));
	QString source = QString::fromUtf8(obs_data_get_string(request_data, "source"));
	if (key.isEmpty()) {
		obs_data_set_string(response_data, "error", "Missing screenKey");
		return;
	}
	if (!g_dock->SetOutputSourceByKey(key, source)) {
		obs_data_set_string(response_data, "error", "Unknown AUX output");
		return;
	}
	obs_data_set_bool(response_data, "success", true);
	obs_data_set_string(response_data, "screenKey", key.toUtf8().constData());
	obs_data_set_string(response_data, "source", source.toUtf8().constData());
	aux_emit_all_output_event();
}

static void aux_set_scale_request(obs_data_t *request_data, obs_data_t *response_data, void *priv_data)
{
	UNUSED_PARAMETER(priv_data);
	obs_data_set_bool(response_data, "success", false);
	if (!g_dock) {
		obs_data_set_string(response_data, "error", "Aux dock unavailable");
		return;
	}

	QString key = QString::fromUtf8(obs_data_get_string(request_data, "screenKey"));
	int scaleMode = (int)obs_data_get_int(request_data, "scaleMode");
	if (key.isEmpty()) {
		obs_data_set_string(response_data, "error", "Missing screenKey");
		return;
	}
	if (!g_dock->SetOutputScaleByKey(key, scaleMode)) {
		obs_data_set_string(response_data, "error", "Unknown AUX output");
		return;
	}
	obs_data_set_bool(response_data, "success", true);
	obs_data_set_string(response_data, "screenKey", key.toUtf8().constData());
	obs_data_set_int(response_data, "scaleMode", scaleMode);
	aux_emit_all_output_event();
}

static void aux_set_state_request(obs_data_t *request_data, obs_data_t *response_data, void *priv_data)
{
	UNUSED_PARAMETER(priv_data);
	obs_data_set_bool(response_data, "success", false);
	if (!g_dock) {
		obs_data_set_string(response_data, "error", "Aux dock unavailable");
		return;
	}

	QString key = QString::fromUtf8(obs_data_get_string(request_data, "screenKey"));
	bool on = obs_data_get_bool(request_data, "on");
	if (key.isEmpty()) {
		obs_data_set_string(response_data, "error", "Missing screenKey");
		return;
	}
	if (!g_dock->SetOutputStateByKey(key, on)) {
		obs_data_set_string(response_data, "error", "Unknown AUX output");
		return;
	}
	obs_data_set_bool(response_data, "success", true);
	obs_data_set_string(response_data, "screenKey", key.toUtf8().constData());
	obs_data_set_bool(response_data, "on", on);
	aux_emit_all_output_event();
}

static void RegisterAuxVendorApi()
{
	g_vendor = obs_websocket_register_vendor("obs-aux-outputs");
	if (!g_vendor) {
		blog(LOG_WARNING, "[obs-aux-outputs] failed to register vendor with obs-websocket");
		return;
	}

	obs_websocket_vendor_register_request(g_vendor, "GetAuxOutputs", aux_get_outputs_request, nullptr);
	obs_websocket_vendor_register_request(g_vendor, "SetAuxOutputSource", aux_set_source_request, nullptr);
	obs_websocket_vendor_register_request(g_vendor, "SetAuxOutputScale", aux_set_scale_request, nullptr);
	obs_websocket_vendor_register_request(g_vendor, "SetAuxOutputState", aux_set_state_request, nullptr);
}
#endif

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
	if (!obs_frontend_add_dock_by_id("aux-outputs", obs_module_text("AuxOutputs.Dock.Title"), dock)) {
		blog(LOG_WARNING, "[obs-aux-outputs] impossibile aggiungere il dock");
		delete dock;
		return;
	}
	obs_frontend_add_event_callback(on_frontend_event, nullptr);
	obs_frontend_add_save_callback(on_save_load, nullptr);

#if AUX_HAS_WEBSOCKET_API
	RegisterAuxVendorApi();
#else
	blog(LOG_WARNING, "[obs-aux-outputs] obs-websocket vendor API unavailable; install obs-websocket and its headers to enable Companion support");
#endif
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(on_frontend_event, nullptr);
	obs_frontend_remove_save_callback(on_save_load, nullptr);
}
