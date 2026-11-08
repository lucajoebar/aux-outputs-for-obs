#pragma once
// Controllo remoto tramite obs-websocket (API "vendor"): permette a Bitfocus Companion,
// Stream Deck o qualsiasi client WebSocket di gestire le uscite aux.
// Vendor: "obs-aux-outputs". Documentazione: COMPANION.md

class AuxDock;

namespace AuxWebSocketApi {
// Da chiamare in obs_module_post_load(), dopo aver creato il dock.
void Register(AuxDock *dock);
// Ferma le richieste prima della chiusura di OBS (evita blocchi in uscita).
void Deactivate();
} // namespace AuxWebSocketApi
