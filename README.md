# Aux Outputs for OBS

🇬🇧 English · 🇮🇹 [Versione italiana](README.it.md)

An OBS Studio plugin that turns every monitor or projector connected to your computer into an **independent aux output**, like the aux outputs of a video mixer. For each output you choose what to show (a scene, a single source, or OBS's Program or Preview) without using OBS's built-in projectors and without touching what is currently on air.

Works on **Windows 10/11 (64-bit)** and **macOS 13 or later** (Apple Silicon and Intel). Requires OBS Studio **33.0 or later**: it is built against OBS 33.0.3, and OBS refuses plugins built for a newer version than its own (only major.minor counts, so any 33.0.x is fine).

> Aux Outputs for OBS is an independent project, not made or endorsed by the OBS Project. Up to version 0.7 it was called *OBS Aux Outputs*.

> **Interface language:** the plugin follows OBS's language. English and Italian are included; any other language falls back to English. Translations are plain `.ini` files in `data/locale`, so adding a language is just a matter of translating one file.

---

## What it does

### One bar per monitor
The **Aux Outputs** dock contains one bar for every monitor that is actually connected, ordered left to right according to the screens' positions. With four video outputs you get four bars; with two you get two.

- The monitor showing the main OBS window is **excluded**, so you don't cover the interface by accident. The option *Include the monitor OBS is on*, in the **⚙** menu at the top of the dock, adds it back (handy for testing with a single screen).
- The number of bars **follows your monitors in real time**: if you plug in or unplug a projector, the dock updates by itself after about half a second.

### What each bar contains
- **Thumbnail** on the left, with the monitor's real aspect ratio. Its border is grey when the output is off, **red when it is on air** and **yellow while the identify screen is shown**. The thumbnail always shows the selected source, even when the output is off, so you can check it before sending it out. How often it is redrawn is set in the **⚙** menu (see below).
- **First row**: the title (output name, monitor name and resolution), which is shortened with "…" when the dock is narrow (the full text appears on hover), then small **NDI**, **OMT**, **ID** and **padlock** buttons and the **⋯** menu.
- **Second row**: the source menu over the whole width and the **OFF / ON AIR** switch.
- **⋯ menu** (also with a right-click on the bar): *Scale*, *Network resolution*, *Rename…* and, for network-only outputs, *Remove…*.
- **Source menu**, with these entries:
  - *Black*
  - *[OBS] Program*: the same picture as OBS's Program, transitions included
  - *[OBS] Preview*: the Preview in Studio Mode; outside Studio Mode it shows the current scene
  - *[Scene] …*: any scene (groups are excluded)
  - *[Source] …*: any source that has video (cameras, captures, media, browser sources…)
- **Scale** (in the ⋯ menu), for when the monitor's resolution differs from the canvas:
  - *Fit*: keeps the aspect ratio without cropping, with black bars if needed
  - *Fill*: covers the whole screen keeping the aspect ratio, cropping the excess
  - *Stretch*: fills the whole screen by distorting the picture
  - *1:1 Center*: native resolution in the middle, no scaling
- **ID button**: shows the identify and test screen on that output (see below).
- **Lock button** (padlock): locks the output (see below).
- **NDI and OMT buttons**: send the output to the network (see below).
- **OFF / ON AIR switch**: opens or closes the output on the monitor.

Changing the source or the scale mode takes effect **immediately**, even while the output is on air.

### Thumbnail refresh rate
The **Thumbnails** entry of the **⚙** menu sets how often all the thumbnails are redrawn:

- *Static*: redrawn only when something changes (source, scale mode, resizing). Lowest cost.
- *1 Hz*: once per second (**default**). Enough to confirm you selected the right thing.
- *5 Hz*: five times per second.
- *Real-time*: about 30 times per second. The most demanding option, with one extra scene render and a small GPU readback per thumbnail per update.

The red/grey border always updates instantly, whatever the rate. The setting is saved in the scene collection. It only affects the thumbnails: the output windows on the monitors always run in real time.

### The output window
When an aux is ON AIR, the plugin opens a borderless window that covers exactly that monitor, with the cursor hidden and a black background. The window is independent of Program and Preview: you can show a source on a projector that is not on air.

- **Esc** in the output window turns that output off. An aux turned off with Esc does not turn itself back on.
- While a source is assigned to an aux, the plugin keeps it **active** (for example a webcam stays open and a video keeps playing) even when it is not in Program.

### Renaming outputs
**Double-click** a bar to give it a name (for example *Stage*, *Hall*, *Control room*). Leaving the field empty restores the default `AUX n` name. The name stays attached to the monitor, and is also the name of the output's NDI/OMT stream. Right-clicking the bar offers *Rename…* too.

### Identify and test screen
The **ID** button of a bar, or **Identify all outputs** in the **⚙** menu (the gear turns yellow while identify screens are on), replaces the picture with a test screen drawn at the monitor's native resolution:

- the output number in large type (`AUX 2`), its name and the monitor's name and resolution, so you see at once which cable goes where;
- a grid, a 1-pixel border with marked corners (all four must be visible on the screen), a centre circle and cross to spot distortion and offsets, and 75% color bars.

An output that is **off** opens only for the test and closes again when the test is removed; an output that is on air goes back to its source. Turning the output off, or pressing Esc on it, also removes the test.

### Locking an output
The **padlock** locks an output during a show: its menu, scale, ID and ON AIR controls are disabled, and Companion, snapshots, hotkeys, *all outputs off* and *identify all* leave it untouched. Click the padlock again to unlock it. The lock is saved in the scene collection.

### Snapshots
A **snapshot** stores the state of every output (source, scale mode, on or off) under a name, so a whole setup can be restored with one click, one Companion button or one hotkey. The row at the top of the dock has the list, the **Recall** button and the **Manage** menu, with *Save as new snapshot…*, *Update with the current state*, *Rename…* and *Delete…* (they act on the snapshot chosen in the list).

- Snapshots are saved in the **scene collection**, like the rest of the setup.
- A dot (●) in the list marks the snapshot that matches the current state of the outputs; it disappears as soon as something is changed by hand.
- When recalling, **locked outputs are skipped**. An output whose monitor is unplugged gets the state when the monitor comes back. If a scene or source of the snapshot no longer exists, that output goes to black (a line in the OBS log says so).
- Saving with an existing name, or updating, replaces that snapshot after asking.
- Renaming keeps the snapshot in the same place in the list, so hotkeys and Companion buttons that recall it by position keep working; a name already used by another snapshot is refused.

### Hotkeys
In *Settings > Hotkeys* the plugin adds, under *Aux Outputs*:

- **AUX 1–8**: on air / off, and identify
- **All outputs off** and **Identify all outputs**
- **Recall snapshot 1–10**, in the order of the list

Locked outputs are respected. The key combinations are the same for every scene collection.

### Network outputs (NDI / OMT)
Every output can also be sent to the network, with the **NDI** and **OMT** buttons on its bar (green while sending). You can use one, the other or both.

- The stream shows exactly what the output shows, identify screen included, at OBS's frame rate. Its **resolution** is chosen per output in *⋯ > Network resolution*: same as the canvas (default), same as the monitor, 3840×2160, 1920×1080, 1280×720, vertical 1080×1920 or 2160×3840, or a custom size. The source fits it with the output's scale mode; changing it does not restart the stream. Below the canvas size the load drops; above it the picture is only enlarged.
- It runs **independently of the monitor**: also while the output is off, or when its monitor is unplugged.
- **Network name**: the output's name (rename the output to give the stream a fixed name), otherwise `AUX n` / `NET n`. On the network it appears as `COMPUTER (name)`.
- **Audio**, as DistroAV does: with *Program* the main OBS mix (track 1); with a single source that has audio (media, capture, VLC…) the audio of that source; scenes, *Preview* and *Black* are sent without audio.
- **NDI** is sent as NDI High Bandwidth and needs the **NDI runtime** on the OBS computer: install [NDI Tools](https://ndi.video/tools/) (free) and restart OBS. If it is missing, turning NDI on shows a reminder with the download link. NDI HX is not supported.
- **OMT** (Open Media Transport, open source) needs nothing: sending is built into the plugin, so it can run next to the official OMT plugin (*omtplugin*). On Intel and AMD it needs a CPU with AVX2 instructions (in practice, 2013 or later). The shared OMT settings apply (ports and discovery server in `settings.xml`). On Windows avoid accented letters in the output name: it may not appear in OMT source lists.
- While **no receiver is connected**, the stream uses no GPU or CPU: drawing and encoding start when someone connects.
- On Windows the first time a stream starts the firewall may ask to allow OBS: without that, other computers do not see the stream.

### Network-only outputs
**+ Network aux (NDI / OMT)**, at the bottom of the dock, adds an output without a monitor, named `NET 1`, `NET 2`… (the number never changes). It has source, scale, ID (the test screen goes to the network), lock, NDI and OMT, but no ON AIR. Right-click the bar to rename or remove it. Network-only outputs are saved in the scene collection and are part of snapshots.

### Reconnecting monitors
- If you unplug a monitor while its output is on, the output switches off immediately without affecting OBS.
- When you plug it back in, the bar reappears with the same source and scale mode, and **the output turns itself back on** if it was on air.
- Monitors are recognized by name and serial number, so the setup stays valid even if you change port or cable.

### Saving
Everything is saved **inside the active scene collection**: each output's source, name, scale mode, on/off state and lock, the snapshots, and the dock options. Each collection therefore has its own aux setup. Only the hotkey combinations are shared by all collections.

- **Switching collection:** when you come back to a collection, the outputs that were on turn on again.
- **OBS startup:** by default the outputs start **off**, to avoid windows appearing on projectors by surprise. The checkbox *Turn outputs on when OBS starts* turns them on at startup as they were when you closed OBS.
- **Deleted or renamed source:** if you delete the assigned scene or source, the output goes to black. If you rename it, the output follows it.

### Remote control (Companion)
The plugin can be driven from **Bitfocus Companion**, Stream Deck or any WebSocket client through obs-websocket, which is built into OBS: choose the source of each output, turn outputs on or off, change the scale mode, show the identify screen, lock outputs, save and recall snapshots, read the state, and receive an event whenever something changes. A ready-made [Companion module](https://github.com/lucajoebar/companion-module-aux-outputs) is available. See [COMPANION.md](COMPANION.md).

---

## Installation

### With the installer (recommended)
Download from the project's **Releases** page:
- **Windows:** `...-windows-x64-installer.exe`
- **macOS:** `...-macos-universal.pkg`

The installers are **not signed**:
- Windows shows the SmartScreen warning: *More info*, then *Run anyway*.
- macOS blocks a double-click: right-click the `.pkg` and choose *Open*, or go to *System Settings > Privacy & Security > Open Anyway*.

Restart OBS and open the dock from **View > Docks > Aux Outputs**.

**Upgrading from 0.7 or earlier** (when the plugin was called *OBS Aux Outputs*): the installers remove the old copy (`obs-aux-outputs`) by themselves, and the hotkeys are carried over. Outputs, snapshots and settings are kept, since they live in OBS's scene collection and configuration. If you had installed it by hand, delete the old `obs-aux-outputs` folder or `obs-aux-outputs.plugin` yourself: with both installed, OBS would load the plugin twice.

### Manually
- **Windows:** copy the plugin folder to `C:\ProgramData\obs-studio\plugins\aux-outputs-for-obs\` (it contains `aux-outputs-for-obs.dll` next to the `data` folder: the layout of OBS 33's Plugin Manager; the older `bin\64bit` layout is shown as *Legacy*).
- **macOS:** copy `aux-outputs-for-obs.plugin` to `~/Library/Application Support/obs-studio/plugins/` (the same place the installer uses, for the current user).

---

## How to use it
1. Connect your projectors and open **Aux Outputs**.
2. Choose **⚙ > Identify all outputs** to see which projector is which and check framing and edges; choose it again to finish.
3. Pick a source in each bar's menu and check it in the thumbnail.
4. Press **OFF** to put the output on air on the monitor.
5. Change the source whenever you like: the output updates instantly.
6. Save the setups you need as **snapshots**, and lock the outputs that must not change during the show.

---

## Known limitations
- **Linux is not supported** (for now).
- **Audio only on the network outputs**, and not for scenes (see *Network outputs*); the monitor outputs are video only.
- **GPU load:** every output redraws the scene in real time, and so do the thumbnails in *Real-time* mode. With many outputs and a large canvas the GPU load grows; use a lower thumbnail rate to reduce it.
- **Sources stay active:** a source assigned to a bar stays active even when its output is off, because the thumbnail displays it.
- **No per-aux Take or transitions:** changing the source is a hard cut.
- **Unsigned installers**, as described above.

## Ideas for the future
Preview and Take for each aux, per-aux transitions and freeze; a region of the canvas per output (for example one wide canvas split across two projectors); thumbnails on Companion buttons.

---

## Troubleshooting
- **I can't see the dock:** restart OBS and check *View > Docks*. If it is missing, make sure OBS is version 33.0 or later. The OBS log says `compiled with newer libobs` when OBS is too old for the plugin.
- **I can't see any bar:** you have a single monitor, or the others are not recognized by the system. Tick *⚙ > Include the monitor OBS is on* to try it out.
- **The output is black:** the selected source no longer exists or has no video yet. Pick the source again from the menu.
- **An output doesn't turn on at startup:** enable *Turn outputs on when OBS starts*.
- **An output ignores Companion, snapshots or hotkeys:** it is locked; unlock it with the padlock.
- **OBS crashes:** send the most recent log file (*Help > Log Files > Show Log Files*).

---

## Building from source
The project is based on [obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate).

```
cmake --preset windows-x64          # on macOS: cmake --preset macos
cmake --build --preset windows-x64 --config RelWithDebInfo
cmake --install build_x64 --config RelWithDebInfo --prefix release/RelWithDebInfo
```

On Windows you need Visual Studio 2022 with the C++ workload; on macOS you need Xcode. The dependencies (OBS and Qt) are downloaded automatically on the first configure.

Alternatively, GitHub Actions builds everything: every commit on the `main` branch produces the Windows installer and the macOS package, and a `v…` tag (for example `v1.0.0`) attaches them to a stable release. Running the workflow by hand with *Publish* creates a pre-release, or a stable release with *Stable*. The version must match `version` in `buildspec.json`.

## Code layout
- `src/plugin-main.cpp`: module entry point, OBS events and saving into the scene collection
- `src/aux_dock.*`: the dock, monitor handling, snapshots, saving and the remote-control functions
- `src/aux_bar.*`: one bar of the dock (source, scale, identify, lock, on air)
- `src/aux_output.*`: the output window, the thumbnail and rendering with the scale modes
- `src/aux_pattern.*`: the identify and test screen
- `src/aux_hotkeys.*`: OBS hotkeys
- `src/aux_common.*`: shared helpers (texts, source lists)
- `src/aux_net.*`: network outputs (NDI and OMT): capture, audio and sending; `src/ndi/` holds the public NDI SDK headers (MIT)
- `src/omt/`: the OMT sender in C++, the network announcement and the VMX codec (MIT); `tests/` checks it against the official receiver, without OBS
- `src/aux_websocket.*`: remote control through obs-websocket (vendor `obs-aux-outputs`); `src/obs-websocket-api.h` is the official obs-websocket header
- `data/locale/*.ini`: interface texts (`en-US.ini` is the base and fallback, `it-IT.ini` is the Italian translation)

## License
See the `LICENSE` file (GNU GPL v2, like the template this project started from).

OMT sending follows the [Open Media Transport](https://github.com/openmediatransport) protocol and includes its VMX codec, libvmx (MIT license, included in `data/OMT-LICENSE.txt`). NDI® is a registered trademark of Vizrt NDI AB; the plugin uses the NDI runtime installed by the user and does not include it.
