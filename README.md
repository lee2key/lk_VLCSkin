# LK Dark

A minimalist dark skin for VLC 3. White controls sit below the video, with elapsed time on the left, play/pause in the center and volume on the right.

![LK Dark window with seek bar and playback controls](docs/preview.png)

## Downloads

[Download the latest release](https://github.com/lee2key/lk_VLCSkin/releases/latest)

| File | What you get |
| --- | --- |
| `LK-Dark.vlt` | The standalone Skins2 theme. Choose this for the appearance and basic playback controls. |
| `LK-Dark-v1.0.0-win64.zip` | The same skin, the optional LK Edges plugin for 64-bit Windows and installation instructions. Choose this for independent fullscreen panels and the volume limit. |
| `SHA256SUMS.txt` | Checksums for both downloads. |

Tested with **VLC 3.0.24 for Windows x64**. The optional DLL targets this version of VLC. Other versions and operating systems have not been tested.

## Install the skin

1. Save `LK-Dark.vlt` in a permanent folder. If you downloaded the Windows package, extract it first.
2. In VLC, open **Tools → Preferences → Interface** and select **Use custom skin**.
3. Choose the VLT file, save and restart VLC. Press **Ctrl+O** to open a video.

VLC opens centered at half the screen width and height on the tested system. Drag the title bar to move the window. Drag the right edge, bottom edge or bottom-right corner to resize it. The square button switches video playback to fullscreen.

The seek bar shows elapsed playback in white. The timer adds hours independently to each value when it reaches one hour. The speaker shows a cross when muted or at zero volume.

## Optional Windows controls

![Speaker icon and numeric volume overlay](docs/volume-preview.png)

With **LK Edges** installed, move the pointer into the top 40 pixels or bottom 96 pixels of fullscreen video to reveal that panel. Move away to hide it. Volume changes briefly show a speaker and a number in the upper-left corner. The plugin limits volume to 100% and handles dragging beyond the slider.

Without the plugin, VLC controls fullscreen panel visibility and can exceed 100% volume. The skin draws the volume scale for 0–100%. The DLL runs inside VLC and affects volume even if you switch skins.

### Install LK Edges

1. Close VLC completely. Back up `%APPDATA%\vlc\vlcrc`.
2. Copy `liblkedges_plugin.dll` from the Windows package to the VLC installation's `plugins\control` folder. The default location is `C:\Program Files\VideoLAN\VLC\plugins\control`. Windows may request administrator permission.
3. Open `vlcrc` in a text editor. In the existing `[core]` section, find `#control=` and replace it with `control=lkedges`. If other control modules are already enabled, append `:lkedges` to the existing value.
4. To avoid duplicate volume indicators, set `osd=0` in the same section. This also disables VLC's other on-screen notifications. Save and restart VLC.

To uninstall, close VLC, remove `lkedges` from the control list, remove its DLL and restore your previous OSD setting. To return to VLC's standard interface, press **Ctrl+P**, select the native interface, save and restart.

### Optional mouse shortcuts

Left-click to play or pause and middle-click to toggle fullscreen require the separate [Pause Click plugin](https://github.com/nurupo/vlc-pause-click-plugin/releases/tag/2.2.0). It is not bundled. Follow its installation guide for VLC 3.0 x64. Enable it as both a video filter and a control interface. Keep `lkedges` in the control list if you use both.

In **Advanced Preferences → Video → Filters → Pause click**, select the left button for playback and the middle button for fullscreen. Disable the plugin's playback icon if you prefer a clear picture.

Repeat, video title display and mouse actions are local VLC preferences. Installing the skin does not change them.

## Build from source

The skin generator draws its assets, validates the XML against VLC's own `skin.dtd` and writes a self-contained VLT archive. It also updates `docs/preview.png`.

Use Python 3.14 with VLC 3.0.24 installed. If VLC is outside the default Windows installation folder, set `VLC_HOME` to the folder containing `vlc.exe`.

```powershell
python -m pip install -r requirements.txt
python build.py
python -m zipfile -t LK-Dark.vlt
```

To build the optional plugin on Windows x64, use Zig 0.13.0 and the [VLC 3.0.24 plugin header](https://github.com/videolan/vlc/blob/3.0.24/include/vlc_plugin.h). Save the header as `dist/vlc_plugin.h` before compiling.

```powershell
New-Item -ItemType Directory -Path dist -Force
Invoke-WebRequest -Uri https://raw.githubusercontent.com/videolan/vlc/3.0.24/include/vlc_plugin.h -OutFile dist/vlc_plugin.h
zig cc -O2 -s -shared -I dist lkedges.c -luser32 -lgdi32 -lcomctl32 -o dist/liblkedges_plugin.dll
```

LK Dark is an independent project and is not affiliated with VideoLAN.
