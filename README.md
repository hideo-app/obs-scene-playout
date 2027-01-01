# Scene Playout (OBS Studio plugin, Windows)

Plays the OBS scenes step by step with **Next** and **Back**, like the slides of
a presentation. Every scene has its own list of actions; the *Go to scene*
action continues with the list of another scene.

## Install

Requirements:
- Windows 10 or 11, 64-bit.
- **OBS Studio 33.1 or newer** (older versions refuse to load the plugin).
- [Microsoft Visual C++ Redistributable (x64)](https://aka.ms/vs/17/release/vc_redist.x64.exe),
  usually already present: OBS needs it too.

Close OBS, run `scene-playout-<version>-windows-x64-installer.exe` from the
Releases page, then start OBS. The installer is not signed: if SmartScreen
stops it, choose *More info > Run anyway*. To uninstall, use the Windows
*Installed apps* page.

Or by hand, with the zip:

1. Close OBS.
2. Get `scene-playout-<version>-windows-x64.zip` from the Releases page.
3. Extract it into `%ProgramData%\obs-studio\plugins` (paste the path in the
   Explorer address bar; create the `plugins` folder if it is missing). You
   should end up with
   `%ProgramData%\obs-studio\plugins\scene-playout\bin\64bit\scene-playout.dll`.
4. Start OBS and turn on `Docks > Scene Playout`.

To uninstall a zip install, close OBS and delete the `scene-playout` folder.

## Usage

Open the dock with `Docks > Scene Playout`, choose a scene and add actions with
**+**. Then press **Start**.

| Action | Notes |
|---|---|
| Show / hide an item | items in groups too; uses the show / hide transition of the item |
| Media playback | play, pause, stop, next; *next* is *Fade out and stop* with Media Clip |
| Turn a filter on / off | of a source or of a scene; can start Move Transition filters |
| Mute / unmute, Volume | |
| Wait | keeps the actions *after* it waiting |
| Go to scene | with the current transition, or one of its own |

Each action starts:
- **on click**: it begins a new numbered step;
- **with the previous one**;
- **after the previous one**: at the end of a wait, or of a media that has
  *waits for the end* ticked. A looping media never ends.

All of them can have a delay. Actions before the first *on click* run by
themselves when the scene comes on air, after the transition.

- **Next** runs the next step. If the current step is still running, it skips the
  waiting and finishes that step.
- **Back** returns to the picture before the step. On the initial state of a scene
  it returns to the scene it came from, as it was left.
- Double click on an action goes to its step (when stopped, it edits the action).
- Drag the rows to change the order. The right button has more commands.
- Assign the keys in *Settings > Hotkeys* ("Scene Playout: ..."): a presentation
  remote usually sends Page Down and Page Up. The keys only work after Start.

The lists are saved in the scene collection.

### Initial state

A scene starts with the **opposite of the first action** on each target: what is
going to be shown starts hidden, what is going to be hidden starts visible, a
filter to be turned on starts off. For the volume it is the *Volume before*
field. Items, filters and audio that are not in the list are never touched.

This is applied when the playout is started and on each change of scene, also
one made by hand in OBS. While the playout is stopped nothing is changed, and
the scenes can be edited freely.

Things that cannot be undone, such as a media already played, have a *When going
back* option.

### Studio mode

Next and Back act on the program. OBS puts a copy of the scene on air: the plugin
changes both the copy and the scene in the list.

## Build

Requirements:

- Visual Studio 2026 (v18) with the C++ desktop workload, and CMake 4.2 or
  newer (the first one that supports it).
- OBS Studio 33.1.0 installed in `C:\Program Files\obs-studio`: the import
  libraries are generated from its DLLs.
- The [OBS Studio 33.1.0 source code](https://github.com/obsproject/obs-studio/archive/refs/tags/33.1.0.zip)
  (only the headers are used).
- Qt 6 from obs-deps:
  [windows-deps-qt6-2025-07-11-x64.zip](https://github.com/obsproject/obs-deps/releases/download/2025-07-11/windows-deps-qt6-2025-07-11-x64.zip).

Extract the two archives next to this repository, with these folder names:

```
<parent folder>
|-- scene-playout          this repository (any name)
|-- obs-src
|   `-- obs-studio-33.1.0   contains libobs, frontend, ...
`-- obs-deps-qt6            contains bin, include, lib, ...
```

To use other locations, pass `-DOBS_BIN_DIR=...`, `-DOBS_SRC_DIR=...` and
`-DQT_DEPS_DIR=...` to the first command.

```
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config RelWithDebInfo
cmake --build build --config RelWithDebInfo --target deploy
```

`deploy` copies the plugin to `%ProgramData%\obs-studio\plugins\scene-playout`
(no admin needed). Restart OBS after deploying.

```
ctest -C RelWithDebInfo --test-dir build
cmake --build build --config RelWithDebInfo --target package_zip
cmake --build build --config RelWithDebInfo --target package_installer
```

`package_installer` also builds the zip, and needs
[Inno Setup 6](https://jrsoftware.org/isinfo.php).

The unit tests (no OBS needed) cover steps, timing, going back and changes of
scene. With `-DSP_BUILD_UI_TEST=ON` a second plugin is built that tries the dock
in a portable copy of OBS: see `tests/ui_obs.cpp`. `package_zip` builds
`build/scene-playout-<version>-windows-x64.zip`, the file to install.

## Known limitations (v0.1)

- Media sources have *Restart playback when source becomes active* on by
  default: they start with the scene, not with the action. Turn it off, or keep
  the source hidden and show it in the same step.
- A transition override set on a scene wins over the one of the *Go to scene*
  action.
- A duplicated scene does not get a copy of the list.
- Next and Back are ignored during a transition.
- Windows only.

## License

Copyright (c) 2026 Gabriele C.

The source code is released under the [MIT License](LICENSE).

The plugin links against libobs and obs-frontend-api, which are licensed under
the GNU General Public License, version 2 or later. The MIT License is
compatible with it, but the **compiled plugin** (the DLL and the zip package)
is a combined work and is distributed under the terms of the GPL: see
[COPYING.GPL-2.0](COPYING.GPL-2.0). If you redistribute the binary, you must
also make the corresponding source code available.
