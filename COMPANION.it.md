# Controllo remoto (Bitfocus Companion / obs-websocket)

🇬🇧 [English version](COMPANION.md) · 🇮🇹 Italiano

OBS Aux Outputs si può controllare a distanza tramite **obs-websocket**, il server WebSocket integrato in OBS Studio (il plugin richiede OBS 33.0 o superiore). Il plugin registra un *vendor* chiamato **`obs-aux-outputs`** con alcune richieste e un evento. Qualsiasi client WebSocket può usarli; qui spieghiamo come usarli da **Bitfocus Companion** (Stream Deck e altre superfici di controllo).

## Configurazione
1. In OBS: *Strumenti > Impostazioni del server WebSocket*, attiva il server e annota la porta (di default 4455) e la password.
2. In Companion aggiungi una connessione con il modulo **OBS Studio** e inserisci indirizzo, porta e password.
3. Su un pulsante aggiungi l'azione **Custom Vendor Request** del modulo OBS e compila:
   - **Vendor name:** `obs-aux-outputs`
   - **Request type:** una delle richieste qui sotto
   - **Request data:** JSON valido, come negli esempi

Quando il plugin parte con obs-websocket disponibile, nel log di OBS compare una riga come `controllo remoto attivo (vendor obs-aux-outputs, API 1, plugin 0.7.0)`. Se invece compare `obs-websocket non disponibile`, attiva il server WebSocket o aggiorna OBS. Se non compare nessuna delle due, il plugin installato è stato compilato senza controllo remoto (versioni precedenti alla 0.7.0): aggiornalo.

## Come indicare un'uscita
Ogni richiesta che agisce su un'uscita la identifica con uno di questi campi:
- `"aux": 1`: il numero del nome predefinito della barra (`AUX 1`, `AUX 2`…), contato da sinistra. I numeri possono cambiare se colleghi o scolleghi monitor.
- `"screen": "<id>"`: l'identificatore stabile del monitor, restituito da `GetState`. Per installazioni fisse è la scelta migliore.

## Richieste

| Richiesta | Dati | Cosa fa |
|---|---|---|
| `GetInfo` | nessuno | Restituisce `pluginVersion` e `apiVersion` (oggi 1): serve a verificare che il plugin ci sia e sia compatibile |
| `GetState` | nessuno | Restituisce tutte le uscite e gli elenchi di scene e fonti |
| `SetSource` | `aux` o `screen`, `source` | Sceglie cosa mostra l'uscita |
| `SetOnAir` | `aux` o `screen`, `onAir` facoltativo | Accende o spegne l'uscita; senza `onAir` inverte lo stato |
| `SetScaleMode` | `aux` o `screen`, `mode` | Imposta la modalità di scala |
| `AllOff` | nessuno | Spegne tutte le uscite |

**`source`** è il nome esatto di una scena o fonte, oppure uno tra `"@program"`, `"@preview"` e `"@black"` (anche una stringa vuota significa nero).
**`mode`** è `"fit"`, `"fill"`, `"stretch"` oppure `"center"`.

Esempi di *Request data*:

```json
{"aux": 1, "source": "Camera 1"}
{"aux": 2, "source": "@program"}
{"aux": 3, "onAir": true}
{"aux": 3}
{"screen": "DELL U2723QE|ABC123", "source": "@black"}
{"aux": 1, "mode": "fill"}
```

Ogni risposta contiene `"success": true`, oppure `"success": false` con un messaggio in `"error"` (per esempio `Aux not found`, `Source not found: …`, `Monitor not available`).

### Risposta di `GetState`
```json
{
  "success": true,
  "auxes": [
    {
      "aux": 1,
      "screen": "DELL U2723QE|ABC123",
      "monitor": "DELL U2723QE",
      "resolution": "3840x2160",
      "name": "Palco",
      "source": "Camera 1",
      "sourceKind": "source",
      "scale": "fit",
      "onAir": true,
      "wantsOn": true,
      "monitorPresent": true
    }
  ],
  "scenes":  [ {"name": "Scena 1"} ],
  "sources": [ {"name": "Camera 1"} ]
}
```
`sourceKind` è `black`, `program`, `preview`, `scene` oppure `source`. `wantsOn` è `true` quando l'uscita era accesa e aspetta il ritorno del suo monitor.

## Evento
`AuxStateChanged` viene emesso un attimo dopo **qualsiasi** cambiamento: anche se avviene dal pannello, quando cambiano i monitor e quando scene o fonti vengono aggiunte, rinominate o rimosse. I dati hanno la stessa forma della risposta di `GetState` (senza `success`).

Il modulo OBS di Companion mostra l'ultimo evento vendor nelle variabili `vendor_event_name`, `vendor_event_type` e `vendor_event_data`. Poiché ogni evento contiene lo stato completo, quelle variabili contengono sempre l'ultimo stato di tutte le uscite e si possono usare per costruire pulsanti che lo riflettono. È disponibile un modulo Companion già pronto (`companion-module-aux-outputs`): offre azioni con menu a tendina, feedback, variabili e preset, così non devi scrivere le richieste a mano.

## Note
- Le richieste funzionano solo con OBS in esecuzione e il plugin caricato. Durante il cambio di scene collection il plugin spegne brevemente le uscite.
- Chi raggiunge il server WebSocket (e conosce la password) può cambiare cosa mostrano i tuoi proiettori. Tieni il server su una rete fidata e usa una password.
