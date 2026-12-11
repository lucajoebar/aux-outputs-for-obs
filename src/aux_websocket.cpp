#include "aux_websocket.hpp"
#include "aux_dock.hpp"
#include "plugin-support.h"

#include <obs-module.h>
#include <util/base.h>

#include <QMetaObject>
#include <QPointer>
#include <QString>
#include <QThread>
#include <atomic>
#include <string>

// Deve venire dopo gli altri include di OBS (definisce funzioni static inline)
#include "obs-websocket-api.h"

namespace {

obs_websocket_vendor g_vendor = nullptr;
QPointer<AuxDock> g_dock;
std::atomic<bool> g_active{false};

// Le richieste arrivano dal thread di obs-websocket: l'interfaccia Qt va usata
// solo dal suo thread, quindi eseguiamo il lavoro lì e aspettiamo il risultato.
template<typename F> bool RunOnUi(F f)
{
	if (!g_active.load() || !g_dock)
		return false;
	if (QThread::currentThread() == g_dock->thread()) {
		f();
		return true;
	}
	QMetaObject::invokeMethod(g_dock.data(), f, Qt::BlockingQueuedConnection);
	return true;
}

QString Str(obs_data_t *d, const char *key)
{
	return QString::fromUtf8(obs_data_get_string(d, key));
}

// Accetta sia 1 che "1"
int IntLoose(obs_data_t *d, const char *key)
{
	if (!obs_data_has_user_value(d, key))
		return 0;
	int v = (int)obs_data_get_int(d, key);
	if (v == 0)
		v = Str(d, key).toInt();
	return v;
}

void Fail(obs_data_t *resp, const char *msg)
{
	obs_data_set_bool(resp, "success", false);
	obs_data_set_string(resp, "error", msg);
}

template<typename F> void Handle(obs_data_t *resp, F f)
{
	AuxDock::ApiResult res;
	bool ran = RunOnUi([&]() { res = f(); });
	if (!ran) {
		res.ok = false;
		res.error = QStringLiteral("Aux Outputs is not available");
	}
	obs_data_set_bool(resp, "success", res.ok);
	if (!res.ok)
		obs_data_set_string(resp, "error", res.error.toUtf8().constData());
}

// ---- Richieste ----

// Versione dell'API remota: va aumentata solo quando cambiano nomi o forma di richieste ed eventi
// già esistenti (modifica incompatibile). Le aggiunte compatibili si annunciano in kFeatures.
constexpr int kApiVersion = 1;

// Funzioni disponibili: il modulo Companion attiva solo le azioni che il plugin supporta,
// così plugin e modulo non devono essere aggiornati per forza insieme.
const char *const kFeatures[] = {"outputs", "sources",   "onair",   "scale", "alloff", "identify",
				 "lock",    "snapshots", "hotkeys", "ndi",   "omt",    "netresolution"};

// {} -> {"pluginVersion":"1.0.0","apiVersion":1,"features":[...]}. Non tocca l'interfaccia.
void HandleGetInfo(obs_data_t *, obs_data_t *resp, void *)
{
	obs_data_set_bool(resp, "success", true);
	obs_data_set_string(resp, "pluginVersion", PLUGIN_VERSION);
	obs_data_set_int(resp, "apiVersion", kApiVersion);
	obs_data_array_t *arr = obs_data_array_create();
	for (const char *f : kFeatures) {
		obs_data_t *item = obs_data_create();
		obs_data_set_string(item, "name", f);
		obs_data_array_push_back(arr, item);
		obs_data_release(item);
	}
	obs_data_set_array(resp, "features", arr);
	obs_data_array_release(arr);
}

// Legge "on"/"locked" come booleano; se manca, la richiesta inverte lo stato (2)
int ModeOf(obs_data_t *req, const char *key)
{
	if (!obs_data_has_user_value(req, key))
		return 2;
	return obs_data_get_bool(req, key) ? 1 : 0;
}

void HandleGetState(obs_data_t *, obs_data_t *resp, void *)
{
	bool ran = RunOnUi([&]() { g_dock->FillState(resp); });
	if (!ran) {
		Fail(resp, "Aux Outputs is not available");
		return;
	}
	obs_data_set_bool(resp, "success", true);
}

// {"aux":1, "source":"Nome scena o fonte" | "@program" | "@preview" | "@black" | ""}
void HandleSetSource(obs_data_t *req, obs_data_t *resp, void *)
{
	if (!obs_data_has_user_value(req, "source")) {
		Fail(resp, "Missing 'source'");
		return;
	}
	int aux = IntLoose(req, "aux");
	QString screen = Str(req, "screen");
	QString src = Str(req, "source");
	Handle(resp, [&]() { return g_dock->ApiSetSource(aux, screen, src); });
}

// {"aux":1, "onAir":true|false}  (senza "onAir" inverte lo stato)
void HandleSetOnAir(obs_data_t *req, obs_data_t *resp, void *)
{
	int aux = IntLoose(req, "aux");
	QString screen = Str(req, "screen");
	int mode = 2;
	if (obs_data_has_user_value(req, "onAir"))
		mode = obs_data_get_bool(req, "onAir") ? 1 : 0;
	Handle(resp, [&]() { return g_dock->ApiSetOnAir(aux, screen, mode); });
}

// {"aux":1, "mode":"fit"|"fill"|"stretch"|"center"}
void HandleSetScaleMode(obs_data_t *req, obs_data_t *resp, void *)
{
	if (!obs_data_has_user_value(req, "mode")) {
		Fail(resp, "Missing 'mode'");
		return;
	}
	int aux = IntLoose(req, "aux");
	QString screen = Str(req, "screen");
	QString mode = Str(req, "mode");
	Handle(resp, [&]() { return g_dock->ApiSetScale(aux, screen, mode); });
}

// {} : spegne tutte le uscite
void HandleAllOff(obs_data_t *, obs_data_t *resp, void *)
{
	Handle(resp, [&]() {
		g_dock->ApiAllOff();
		return AuxDock::ApiResult();
	});
}

// {"aux":1, "on":true|false}  (senza "on" inverte lo stato)
void HandleSetIdentify(obs_data_t *req, obs_data_t *resp, void *)
{
	int aux = IntLoose(req, "aux");
	QString screen = Str(req, "screen");
	int mode = ModeOf(req, "on");
	Handle(resp, [&]() { return g_dock->ApiSetIdentify(aux, screen, mode); });
}

// {"aux":1, "locked":true|false}  (senza "locked" inverte lo stato)
void HandleSetLock(obs_data_t *req, obs_data_t *resp, void *)
{
	int aux = IntLoose(req, "aux");
	QString screen = Str(req, "screen");
	int mode = ModeOf(req, "locked");
	Handle(resp, [&]() { return g_dock->ApiSetLock(aux, screen, mode); });
}

// {"name":"Apertura"} : salva lo stato attuale (sostituisce uno snapshot con lo stesso nome)
void HandleSaveSnapshot(obs_data_t *req, obs_data_t *resp, void *)
{
	QString name = Str(req, "name");
	Handle(resp, [&]() { return g_dock->SaveSnapshot(name); });
}

// {"name":"Apertura"} oppure {"index":1}
void HandleRecallSnapshot(obs_data_t *req, obs_data_t *resp, void *)
{
	QString name = Str(req, "name");
	int index = IntLoose(req, "index");
	if (name.isEmpty() && index <= 0) {
		Fail(resp, "Missing 'name' or 'index'");
		return;
	}
	Handle(resp, [&]() { return name.isEmpty() ? g_dock->RecallSnapshotAt(index) : g_dock->RecallSnapshot(name); });
}

// {"name":"Apertura"}
void HandleDeleteSnapshot(obs_data_t *req, obs_data_t *resp, void *)
{
	QString name = Str(req, "name");
	Handle(resp, [&]() { return g_dock->DeleteSnapshot(name); });
}

void HandleRenameSnapshot(obs_data_t *req, obs_data_t *resp, void *)
{
	QString name = Str(req, "name");
	QString newName = Str(req, "newName");
	Handle(resp, [&]() { return g_dock->RenameSnapshot(name, newName); });
}

// {"aux":1, "protocol":"ndi"|"omt", "on":true|false}  (senza "on" inverte lo stato)
void HandleSetNetwork(obs_data_t *req, obs_data_t *resp, void *)
{
	if (!obs_data_has_user_value(req, "protocol")) {
		Fail(resp, "Missing 'protocol'");
		return;
	}
	int aux = IntLoose(req, "aux");
	QString screen = Str(req, "screen");
	QString protocol = Str(req, "protocol");
	int mode = ModeOf(req, "on");
	Handle(resp, [&]() { return g_dock->ApiSetNetwork(aux, screen, protocol, mode); });
}

// {"aux":1, "resolution":"canvas"|"monitor"|"1920x1080"}
void HandleSetNetworkResolution(obs_data_t *req, obs_data_t *resp, void *)
{
	if (!obs_data_has_user_value(req, "resolution")) {
		Fail(resp, "Missing 'resolution'");
		return;
	}
	int aux = IntLoose(req, "aux");
	QString screen = Str(req, "screen");
	QString res = Str(req, "resolution");
	Handle(resp, [&]() { return g_dock->ApiSetNetworkResolution(aux, screen, res); });
}

void EmitState()
{
	if (!g_active.load() || !g_vendor || !g_dock)
		return;
	obs_data_t *d = obs_data_create();
	g_dock->FillState(d);
	// Evita eventi ripetuti: si emette solo se lo stato è davvero cambiato (thread dell'interfaccia)
	static std::string last;
	const char *json = obs_data_get_json(d);
	if (json && last == json) {
		obs_data_release(d);
		return;
	}
	if (json)
		last = json;
	obs_websocket_vendor_emit_event(g_vendor, "AuxStateChanged", d);
	obs_data_release(d);
}

void RegisterRequest(const char *name, obs_websocket_request_callback_function cb)
{
	if (!obs_websocket_vendor_register_request(g_vendor, name, cb, nullptr))
		obs_log(LOG_WARNING, "impossibile registrare la richiesta %s", name);
}

} // namespace

namespace AuxWebSocketApi {

void Register(AuxDock *dock)
{
	g_dock = dock;
	g_vendor = obs_websocket_register_vendor("obs-aux-outputs");
	if (!g_vendor) {
		obs_log(LOG_WARNING, "obs-websocket non disponibile: controllo remoto (Companion) disattivato");
		return;
	}
	g_active = true;

	RegisterRequest("GetInfo", HandleGetInfo);
	RegisterRequest("GetState", HandleGetState);
	RegisterRequest("SetSource", HandleSetSource);
	RegisterRequest("SetOnAir", HandleSetOnAir);
	RegisterRequest("SetScaleMode", HandleSetScaleMode);
	RegisterRequest("AllOff", HandleAllOff);
	RegisterRequest("SetIdentify", HandleSetIdentify);
	RegisterRequest("SetLock", HandleSetLock);
	RegisterRequest("SaveSnapshot", HandleSaveSnapshot);
	RegisterRequest("RecallSnapshot", HandleRecallSnapshot);
	RegisterRequest("DeleteSnapshot", HandleDeleteSnapshot);
	RegisterRequest("RenameSnapshot", HandleRenameSnapshot);
	RegisterRequest("SetNetwork", HandleSetNetwork);
	RegisterRequest("SetNetworkResolution", HandleSetNetworkResolution);

	QObject::connect(dock, &AuxDock::StateChanged, dock, []() { EmitState(); });
	obs_log(LOG_INFO, "controllo remoto attivo (vendor obs-aux-outputs, API %d, plugin %s)", kApiVersion,
		PLUGIN_VERSION);
}

void Deactivate()
{
	g_active = false;
}

} // namespace AuxWebSocketApi
