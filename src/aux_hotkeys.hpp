#pragma once
// Hotkey di OBS (Impostazioni > Tasti di scelta rapida) per le uscite aux:
// AUX 1-8 in onda/spenta e identificazione, spegni tutte, identifica tutte, richiamo snapshot 1-10.
// Le combinazioni valgono per tutte le scene collection: sono salvate nella cartella di
// configurazione del plugin (hotkeys.json).

class AuxDock;

namespace AuxHotkeys {
void Register(AuxDock *dock); // in obs_module_post_load, dopo aver creato il dock
void Save();                  // salva le combinazioni attuali
void Unregister();            // in obs_module_unload
} // namespace AuxHotkeys
