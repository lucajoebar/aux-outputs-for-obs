#include "aux_hotkeys.hpp"
#include "aux_common.hpp"
#include "aux_dock.hpp"

#include <obs-module.h>
#include <util/bmem.h>
#include <util/platform.h>

#include <QMetaObject>
#include <QPointer>
#include <QString>
#include <cstdint>
#include <string>
#include <vector>

namespace {

enum class Kind { ToggleAux, IdentifyAux, AllOff, IdentifyAll, RecallSnapshot };

struct Hotkey {
	Kind kind;
	int index; // numero dell'uscita o dello snapshot (da 1)
	std::string name;
	obs_hotkey_id id = OBS_INVALID_HOTKEY_ID;
};

constexpr int kAuxSlots = 8;
constexpr int kSnapshotSlots = 10;

std::vector<Hotkey> g_hotkeys;
QPointer<AuxDock> g_dock;

// Sul thread dell'interfaccia. Le uscite bloccate sono rispettate dalle funzioni del dock.
void Run(const Hotkey &h)
{
	if (!g_dock)
		return;
	switch (h.kind) {
	case Kind::ToggleAux:
		g_dock->ApiSetOnAir(h.index, QString(), 2);
		break;
	case Kind::IdentifyAux:
		g_dock->ApiSetIdentify(h.index, QString(), 2);
		break;
	case Kind::AllOff:
		g_dock->ApiAllOff();
		break;
	case Kind::IdentifyAll:
		g_dock->IdentifyAll(!g_dock->AnyIdentifying());
		break;
	case Kind::RecallSnapshot:
		g_dock->RecallSnapshotAt(h.index);
		break;
	}
}

// Le hotkey arrivano dal thread delle hotkey di OBS: il lavoro va fatto sul thread dell'interfaccia
void OnHotkey(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	if (!pressed || !g_dock)
		return;
	size_t i = (size_t)(uintptr_t)data;
	QMetaObject::invokeMethod(
		g_dock.data(),
		[i]() {
			if (i < g_hotkeys.size())
				Run(g_hotkeys[i]);
		},
		Qt::QueuedConnection);
}

void Add(Kind kind, int index, const char *name)
{
	g_hotkeys.push_back({kind, index, name, OBS_INVALID_HOTKEY_ID});
}

QString Description(const Hotkey &h)
{
	switch (h.kind) {
	case Kind::ToggleAux:
		return Tr("AuxOutputs.Hotkey.OnAir").arg(h.index);
	case Kind::IdentifyAux:
		return Tr("AuxOutputs.Hotkey.Identify").arg(h.index);
	case Kind::AllOff:
		return Tr("AuxOutputs.Hotkey.AllOff");
	case Kind::IdentifyAll:
		return Tr("AuxOutputs.Hotkey.IdentifyAll");
	case Kind::RecallSnapshot:
		return Tr("AuxOutputs.Hotkey.Snapshot").arg(h.index);
	}
	return QString();
}

char *ConfigFile()
{
	return obs_module_config_path("hotkeys.json");
}

// Fino alla 0.7 il plugin si chiamava "obs-aux-outputs": le combinazioni salvate allora stanno
// nella cartella di configurazione con quel nome, accanto a quella attuale.
std::string LegacyConfigFile()
{
	char *dir = obs_module_config_path("");
	if (!dir)
		return std::string();
	std::string path(dir);
	bfree(dir);
	while (!path.empty() && (path.back() == '/' || path.back() == '\\'))
		path.pop_back();
	size_t sep = path.find_last_of("/\\");
	if (sep == std::string::npos)
		return std::string();
	return path.substr(0, sep + 1) + "obs-aux-outputs/hotkeys.json";
}

} // namespace

namespace AuxHotkeys {

void Register(AuxDock *dock)
{
	g_dock = dock;
	g_hotkeys.clear();
	for (int n = 1; n <= kAuxSlots; n++) {
		Add(Kind::ToggleAux, n, ("obs_aux_outputs.aux" + std::to_string(n) + "_onair").c_str());
		Add(Kind::IdentifyAux, n, ("obs_aux_outputs.aux" + std::to_string(n) + "_identify").c_str());
	}
	Add(Kind::AllOff, 0, "obs_aux_outputs.all_off");
	Add(Kind::IdentifyAll, 0, "obs_aux_outputs.identify_all");
	for (int n = 1; n <= kSnapshotSlots; n++)
		Add(Kind::RecallSnapshot, n, ("obs_aux_outputs.snapshot" + std::to_string(n)).c_str());

	for (size_t i = 0; i < g_hotkeys.size(); i++) {
		Hotkey &h = g_hotkeys[i];
		h.id = obs_hotkey_register_frontend(h.name.c_str(), Description(h).toUtf8().constData(), OnHotkey,
						    (void *)(uintptr_t)i);
	}

	// Combinazioni salvate in precedenza
	char *path = ConfigFile();
	obs_data_t *data = path ? obs_data_create_from_json_file_safe(path, "bak") : nullptr;
	bfree(path);
	if (!data) {
		std::string legacy = LegacyConfigFile();
		if (!legacy.empty() && os_file_exists(legacy.c_str()))
			data = obs_data_create_from_json_file_safe(legacy.c_str(), "bak");
	}
	if (data) {
		for (const Hotkey &h : g_hotkeys) {
			obs_data_array_t *arr = obs_data_get_array(data, h.name.c_str());
			if (arr) {
				obs_hotkey_load(h.id, arr);
				obs_data_array_release(arr);
			}
		}
		obs_data_release(data);
	}
}

void Save()
{
	if (g_hotkeys.empty())
		return;
	char *dir = obs_module_config_path("");
	if (dir) {
		os_mkdirs(dir);
		bfree(dir);
	}
	obs_data_t *data = obs_data_create();
	for (const Hotkey &h : g_hotkeys) {
		obs_data_array_t *arr = obs_hotkey_save(h.id);
		obs_data_set_array(data, h.name.c_str(), arr);
		obs_data_array_release(arr);
	}
	char *path = ConfigFile();
	if (path) {
		obs_data_save_json_safe(data, path, "tmp", "bak");
		bfree(path);
	}
	obs_data_release(data);
}

void Unregister()
{
	for (Hotkey &h : g_hotkeys)
		if (h.id != OBS_INVALID_HOTKEY_ID)
			obs_hotkey_unregister(h.id);
	g_hotkeys.clear();
	g_dock = nullptr;
}

} // namespace AuxHotkeys
