# Remote control (Bitfocus Companion / obs-websocket)

🇬🇧 English · 🇮🇹 [Versione italiana](COMPANION.it.md)

OBS Aux Outputs can be controlled remotely through **obs-websocket**, the WebSocket server built into OBS Studio (the plugin itself requires OBS 33.0 or later). The plugin registers a *vendor* called **`obs-aux-outputs`** with a handful of requests and one event. Any WebSocket client can use them; this page shows how to use them from **Bitfocus Companion** (Stream Deck and other control surfaces).

## Setup
1. In OBS: *Tools > WebSocket Server Settings*, enable the server and note the port (4455 by default) and the password.
2. In Companion, add a connection with the **OBS Studio** module and enter the address, port and password.
3. On a button, add the OBS module's **Custom Vendor Request** action and fill in:
   - **Vendor name:** `obs-aux-outputs`
   - **Request type:** one of the requests below
   - **Request data:** valid JSON, as shown below

When the plugin starts with obs-websocket available, the OBS log contains a line like `controllo remoto attivo (vendor obs-aux-outputs, API 1, plugin 0.7.0)`. If it says `obs-websocket non disponibile`, enable the WebSocket server or update OBS. If neither line is there, the installed plugin was built without remote control (versions before 0.7.0): update it.

## Addressing an output
Every request that acts on an output identifies it with one of:
- `"aux": 1` — the number in the bar's default name (`AUX 1`, `AUX 2`…), counted from the left. Numbers can change if you plug or unplug monitors.
- `"screen": "<id>"` — the monitor's stable id, as returned by `GetState`. Prefer this for fixed installations.

## Requests

| Request | Data | What it does |
|---|---|---|
| `GetInfo` | none | Returns `pluginVersion` and `apiVersion` (currently 1): use it to check that the plugin is there and compatible |
| `GetState` | none | Returns all outputs plus the lists of scenes and sources |
| `SetSource` | `aux` or `screen`, `source` | Chooses what the output shows |
| `SetOnAir` | `aux` or `screen`, optional `onAir` | Turns the output on or off; without `onAir` it toggles |
| `SetScaleMode` | `aux` or `screen`, `mode` | Sets the scale mode |
| `AllOff` | none | Turns all outputs off |

**`source`** is the exact name of a scene or source, or one of `"@program"`, `"@preview"`, or `"@black"` (an empty string also means black).
**`mode`** is `"fit"`, `"fill"`, `"stretch"` or `"center"`.

Examples of *Request data*:

```json
{"aux": 1, "source": "Camera 1"}
{"aux": 2, "source": "@program"}
{"aux": 3, "onAir": true}
{"aux": 3}
{"screen": "DELL U2723QE|ABC123", "source": "@black"}
{"aux": 1, "mode": "fill"}
```

Every response contains `"success": true`, or `"success": false` with an `"error"` message (for example `Aux not found`, `Source not found: …`, `Monitor not available`).

### `GetState` response
```json
{
  "success": true,
  "auxes": [
    {
      "aux": 1,
      "screen": "DELL U2723QE|ABC123",
      "monitor": "DELL U2723QE",
      "resolution": "3840x2160",
      "name": "Stage",
      "source": "Camera 1",
      "sourceKind": "source",
      "scale": "fit",
      "onAir": true,
      "wantsOn": true,
      "monitorPresent": true
    }
  ],
  "scenes":  [ {"name": "Scene 1"} ],
  "sources": [ {"name": "Camera 1"} ]
}
```
`sourceKind` is `black`, `program`, `preview`, `scene` or `source`. `wantsOn` is `true` when the output was on and is waiting for its monitor to come back.

## Event
`AuxStateChanged` is emitted a moment after **any** change, including changes made from the dock itself, when monitors change, and when scenes or sources are added, renamed or removed. Its data has the same shape as the `GetState` response (without `success`).

Companion's OBS module shows the last vendor event in the variables `vendor_event_name`, `vendor_event_type` and `vendor_event_data`. Since each event carries the complete state, those variables always hold the latest state of all outputs and can be used to build buttons that reflect it. A ready-made Companion module is available (`companion-module-aux-outputs`): it offers actions with dropdowns, feedback, variables and presets, so you do not have to write the requests by hand.

## Notes
- Requests only work while OBS is running and the plugin is loaded. During a scene collection change the outputs are briefly turned off by the plugin.
- Anyone who can reach the WebSocket server (and knows the password) can change what is shown on your projectors. Keep the server on a trusted network and use a password.
