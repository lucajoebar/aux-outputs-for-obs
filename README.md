# OBS Aux Outputs

🇬🇧 English · 🇮🇹 [Versione italiana](README.it.md)

An OBS Studio plugin that turns every monitor or projector connected to your computer into an **independent aux output**, like the aux outputs of a video mixer. For each output you choose what to show (a scene, a single source, or OBS's Program or Preview) without using OBS's built-in projectors and without touching what is currently on air.

Works on **Windows** and **macOS**. Requires OBS Studio **33.0 or later**: it is built against OBS 33.0.1, and OBS refuses plugins built for a newer version than its own.

> **Interface language:** the plugin follows OBS's language. English and Italian are included; any other language falls back to English. Translations are plain `.ini` files in `data/locale`, so adding a language is just a matter of translating one file.

---

## What it does

### One bar per monitor
The **Aux Outputs** dock contains one bar for every monitor that is actually connected, ordered left to right according to the screens' positions. With four video outputs you get four bars; with two you get two.

- The monitor showing the main OBS window is **excluded**, so you don't cover the interface by accident. The checkbox *Include the monitor OBS is on* adds it back (handy for testing with a single screen).
- The number of bars **follows your monitors in real time**: if you plug in or unplug a projector, the dock updates by itself after about half a second.

### What each bar contains
- **Thumbnail** on the left, with the monitor's real aspect ratio. Its border is grey when the output is off and **red when it is on air**. The thumbnail always shows the selected source, even when the output is off, so you can check it before sending it out. How often it is redrawn is set by the dock's *Thumbnails* selector (see below).
- **Title**: the output's name plus the monitor's name and resolution (for example `AUX 2 · DELL U2723QE (3840×2160)`).
- **Source menu**, with these entries:
  - *Black*
  - *[OBS] Program*: the same picture as OBS's Program, transitions included
  - *[OBS] Preview*: the Preview in Studio Mode; outside Studio Mode it shows the current scene
  - *[Scene] …*: any scene (groups are excluded)
  - *[Source] …*: any source that has video (cameras, captures, media, browser sources…)
- **Scale mode**, for when the monitor's resolution differs from the canvas:
  - *Fit*: keeps the aspect ratio without cropping, with black bars if needed
  - *Fill*: covers the whole screen keeping the aspect ratio, cropping the excess
  - *Stretch*: fills the whole screen by distorting the picture
  - *1:1 Center*: native resolution in the middle, no scaling
- **OFF / ON AIR switch**: opens or closes the output on the monitor.

Changing the source or the scale mode takes effect **immediately**, even while the output is on air.

### Thumbnail refresh rate
A single selector at the top of the dock, **Thumbnails**, sets how often all the thumbnails are redrawn:

- *Static*: redrawn only when something changes (source, scale mode, resizing). Lowest cost.
- *1 Hz*: once per second (**default**). Enough to confirm you selected the right thing.
- *5 Hz*: five times per second.
- *Real-time*: every OBS frame. The most GPU-hungry option, with one extra scene render per thumbnail per frame.

The red/grey border always updates instantly, whatever the rate. The setting is saved in the scene collection. It only affects the thumbnails: the output windows on the monitors always run in real time.

### The output window
When an aux is ON AIR, the plugin opens a borderless window that covers exactly that monitor, with the cursor hidden and a black background. The window is independent of Program and Preview: you can show a source on a projector that is not on air.

- **Esc** in the output window turns that output off. An aux turned off with Esc does not turn itself back on.
- While a source is assigned to an aux, the plugin keeps it **active** (for example a webcam stays open and a video keeps playing) even when it is not in Program.

### Renaming outputs
**Double-click** a bar to give it a name (for example *Stage*, *Hall*, *Control room*). Leaving the field empty restores the default `AUX n` name. The name stays attached to the monitor.

### Reconnecting monitors
- If you unplug a monitor while its output is on, the output switches off immediately without affecting OBS.
- When you plug it back in, the bar reappears with the same source and scale mode, and **the output turns itself back on** if it was on air.
- Monitors are recognized by name and serial number, so the setup stays valid even if you change port or cable.

### Saving
Everything is saved **inside the active scene collection**: each output's source, name, scale mode, on/off state, and the two dock options. Each collection therefore has its own aux setup.

- **Switching collection:** when you come back to a collection, the outputs that were on turn on again.
- **OBS startup:** by default the outputs start **off**, to avoid windows appearing on projectors by surprise. The checkbox *Turn outputs on when OBS starts* turns them on at startup as they were when you closed OBS.
- **Deleted or renamed source:** if you delete the assigned scene or source, the output goes to black. If you rename it, the output follows it.

### Remote control (Companion)
The plugin can be driven from **Bitfocus Companion**, Stream Deck or any WebSocket client through obs-websocket, which is built into OBS: choose the source of each output, turn outputs on or off, change the scale mode, read the state, and receive an event whenever something changes. A ready-made Companion module is available. See [COMPANION.md](COMPANION.md).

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

### Manually
- **Windows:** copy the plugin folder to `C:\ProgramData\obs-studio\plugins\obs-aux-outputs\` (it contains `bin\64bit\obs-aux-outputs.dll`).
- **macOS:** copy `obs-aux-outputs.plugin` to `~/Library/Application Support/obs-studio/plugins/`.

---

## How to use it
1. Connect your projectors and open **Aux Outputs**.
2. Pick a source in each bar's menu and check it in the thumbnail.
3. Press **OFF** to put the output on air on the monitor.
4. Change the source whenever you like: the output updates instantly.

---

## Known limitations
- **Linux is not supported** (for now).
- **Video only:** the plugin does not handle audio.
- **GPU load:** every output redraws the scene in real time, and so do the thumbnails in *Real-time* mode. With many outputs and a large canvas the GPU load grows; use a lower thumbnail rate to reduce it.
- **Sources stay active:** a source assigned to a bar stays active even when its output is off, because the thumbnail displays it.
- **No per-aux Take or transitions:** changing the source is a hard cut.
- **Unsigned installers**, as described above.

## Ideas for the future
Preview and Take for each aux, per-aux transitions, quick buttons (black, freeze, copy Program), and OBS hotkeys.

---

## Troubleshooting
- **I can't see the dock:** restart OBS and check *View > Docks*. If it is missing, make sure OBS is version 33.0 or later. The OBS log says `compiled with newer libobs` when OBS is too old for the plugin.
- **I can't see any bar:** you have a single monitor, or the others are not recognized by the system. Tick *Include the monitor OBS is on* to try it out.
- **The output is black:** the selected source no longer exists or has no video yet. Pick the source again from the menu.
- **An output doesn't turn on at startup:** enable *Turn outputs on when OBS starts*.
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

Alternatively, GitHub Actions builds everything: every commit on the `main` branch produces the Windows installer and the macOS package, and a `v…` tag (for example `v0.3.0`) attaches them to a release. The tag's version must match `version` in `buildspec.json`.

## Code layout
- `src/plugin-main.cpp`: module entry point, OBS events and saving into the scene collection
- `src/aux_dock.*`: the dock, the bars and monitor handling
- `src/aux_output.*`: the output window, the thumbnail and rendering with the scale modes
- `src/aux_websocket.*`: remote control through obs-websocket (vendor `obs-aux-outputs`); `src/obs-websocket-api.h` is the official obs-websocket header
- `data/locale/*.ini`: interface texts (`en-US.ini` is the base and fallback, `it-IT.ini` is the Italian translation)

## License
See the `LICENSE` file (GNU GPL v2, like the template this project started from).
