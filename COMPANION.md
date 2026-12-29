# Remote control (Bitfocus Companion / obs-websocket)

🇬🇧 English · 🇮🇹 [Versione italiana](COMPANION.it.md)

Aux Outputs for OBS can be controlled remotely through **obs-websocket**, the WebSocket server built into OBS Studio (the plugin itself requires OBS 33.0 or later). The plugin registers a *vendor* called **`obs-aux-outputs`** (the name stayed the same when the plugin was renamed, so existing buttons keep working) with a handful of requests and one event. Any WebSocket client can use them; this page shows how to use them from **Bitfocus Companion** (Stream Deck and other control surfaces).

## Setup
1. In OBS: *Tools > WebSocket Server Settings*, enable the server and note the port (4455 by default) and the password.
2. In Companion, add a connection with the **OBS Studio** module and enter the address, port and password.
3. On a button, add the OBS module's **Custom Vendor Request** action and fill in:
   - **Vendor name:** `obs-aux-outputs`
   - **Request type:** one of the requests below
   - **Request data:** valid JSON, as shown below

When the plugin starts with obs-websocket available, the OBS log contains a line like `controllo remoto attivo (vendor obs-aux-outputs, API 1, plugin 1.0.0)`. If it says `obs-websocket non disponibile`, enable the WebSocket server or update OBS. If neither line is there, the installed plugin was built without remote control (versions before 0.7.0): update it.

## Addressing an output
Every request that acts on an output identifies it with one of:
- `"aux": 1` — the position of the bar in the dock: first the outputs with a monitor (`AUX 1`, `AUX 2`…, counted from the left), then the network-only ones (`NET 1`, `NET 2`…). Numbers can change if you plug or unplug monitors.
- `"screen": "<id>"` — the output's stable id, as returned by `GetState`: the monitor id, or `net:1`, `net:2`… for network-only outputs. Prefer this for fixed installations.

## Requests

| Request | Data | What it does |
|---|---|---|
| `GetInfo` | none | Returns `pluginVersion`, `apiVersion` (currently 1) and `features`: use it to check that the plugin is there and what it can do |
| `GetState` | none | Returns all outputs, the lists of scenes and sources, and the snapshots |
| `SetSource` | `aux` or `screen`, `source` | Chooses what the output shows |
| `SetOnAir` | `aux` or `screen`, optional `onAir` | Turns the output on or off; without `onAir` it toggles |
| `SetScaleMode` | `aux` or `screen`, `mode` | Sets the scale mode |
| `AllOff` | none | Turns off all outputs that are not locked, and removes the identify screens |
| `SetIdentify` | `aux` or `screen`, optional `on` | Shows or hides the identify and test screen; without `on` it toggles (1.0.0) |
| `SetLock` | `aux` or `screen`, optional `locked` | Locks or unlocks the output; without `locked` it toggles (1.0.0) |
| `SaveSnapshot` | `name` | Saves the state of all outputs under this name, replacing a snapshot with the same name (1.0.0) |
| `RecallSnapshot` | `name` or `index` | Restores a snapshot; `index` counts from 1 in the order of the list (1.0.0) |
| `DeleteSnapshot` | `name` | Deletes a snapshot (1.0.0) |
| `RenameSnapshot` | `name`, `newName` | Renames a snapshot, keeping its place in the list (1.0.0) |
| `SetNetworkResolution` | `aux` or `screen`, `resolution` (`"canvas"`, `"monitor"` or `"1920x1080"`) | Sets the resolution of the output's NDI/OMT stream; the stream keeps running (1.2.0) |
| `SetNetwork` | `aux` or `screen`, `protocol` (`"ndi"` or `"omt"`), optional `on` | Sends the output over NDI or OMT, or stops it; without `on` it toggles. Errors: `NDI runtime not installed`, `OMT not supported by this CPU` (1.1.0) |

A **locked** output refuses `SetSource`, `SetOnAir`, `SetScaleMode` and turning on `SetIdentify` with the error `Output locked`; `AllOff` and `RecallSnapshot` skip it. Only `SetLock` changes it.

### Features
`GetInfo` lists what the plugin can do in `features`, for example `[{"name":"snapshots"}, …]`. The names are `outputs`, `sources`, `onair`, `scale`, `alloff` (all versions), and `identify`, `lock`, `snapshots`, `hotkeys` (1.0.0), `ndi`, `omt` (1.1.0) and `netresolution` (1.2.0). New requests are added as features without changing `apiVersion`, so a client can work with older and newer plugins; `apiVersion` only changes if an existing request changes in an incompatible way. Plugin 0.7.0 sends no `features`: treat it as the first five.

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
{"aux": 2, "on": true}
{"aux": 2, "locked": true}
{"name": "Opening"}
{"index": 1}
{"name": "Opening", "newName": "Opening - Act 1"}
```

Every response contains `"success": true`, or `"success": false` with an `"error"` message (for example `Aux not found`, `Source not found: …`, `Monitor not available`, `Output locked`, `Snapshot not found: …`, `Snapshot name already in use: …`).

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
      "monitorPresent": true,
      "identify": false,
      "locked": false,
      "virtual": false,
      "label": "AUX 1",
      "ndi": true,
      "omt": false,
      "streamName": "Stage",
      "netResolution": "canvas",
      "netWidth": 1920,
      "netHeight": 1080
    }
  ],
  "scenes":  [ {"name": "Scene 1"} ],
  "sources": [ {"name": "Camera 1"} ],
  "snapshots": [ {"name": "Opening", "index": 1, "active": true} ],
  "lastSnapshot": "Opening",
  "ndiAvailable": true,
  "omtAvailable": true
}
```
`sourceKind` is `black`, `program`, `preview`, `scene` or `source`. `wantsOn` is `true` when the output was on and is waiting for its monitor to come back. A snapshot is `active` when the current state of all its outputs matches it; `lastSnapshot` is the one recalled or saved last. `identify`, `locked`, `snapshots` and `lastSnapshot` exist from 1.0.0. `virtual` is `true` for network-only outputs (`NET n`, `label` is the default name); `ndi`/`omt` tell whether the output is being sent over that protocol, with the network name in `streamName`; `ndiAvailable` is `false` when the NDI runtime is not installed on the OBS computer. These fields exist from 1.1.0; `netResolution` (`canvas`, `monitor` or `WxH`) with the resulting `netWidth`/`netHeight` from 1.2.0.

## Event
`AuxStateChanged` is emitted a moment after **any** change, including changes made from the dock itself, when monitors change, and when scenes or sources are added, renamed or removed. Its data has the same shape as the `GetState` response (without `success`).

Companion's OBS module shows the last vendor event in the variables `vendor_event_name`, `vendor_event_type` and `vendor_event_data`. Since each event carries the complete state, those variables always hold the latest state of all outputs and can be used to build buttons that reflect it. A ready-made Companion module is available ([companion-module-aux-outputs](https://github.com/lucajoebar/companion-module-aux-outputs), 1.0.0 or later for snapshots, identify and lock): it offers actions with dropdowns, feedback, variables and presets, so you do not have to write the requests by hand.

## Notes
- Requests only work while OBS is running and the plugin is loaded. During a scene collection change the outputs are briefly turned off by the plugin.
- Anyone who can reach the WebSocket server (and knows the password) can change what is shown on your projectors. Keep the server on a trusted network and use a password.
