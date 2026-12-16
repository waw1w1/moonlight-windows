<div align="center">
  <p><strong>English</strong> · <a href="README.zh-CN.md">简体中文</a></p>
  <img src="app/res/moonbeam.png" width="112" alt="Moonbeam">
  <h1>Moonbeam Windows</h1>
  <p><strong>Play PC games and use your remote desktop on a Windows PC or tablet.</strong></p>
  <p>
    <img src="https://img.shields.io/badge/Windows-10%2B-0969DA" alt="Windows 10+">
    <a href="https://github.com/waw1w1/sunbeam"><img src="https://img.shields.io/badge/Host-Sunbeam-ED8911" alt="Host Sunbeam"></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/License-GPLv3-F5B625" alt="GPLv3"></a>
  </p>
  <p>
    <a href="https://github.com/waw1w1/moonlight-windows/releases/latest"><strong>Download Moonbeam</strong></a> ·
    <a href="https://github.com/waw1w1/sunbeam/releases">Download Sunbeam</a> ·
    <a href="#quick-start">Quick start</a> ·
    <a href="#host-compatibility">Host compatibility</a> ·
    <a href="https://github.com/waw1w1/moonlight-windows/issues">Report an issue</a>
  </p>
</div>

Moonbeam is an independently maintained Windows client based on [Moonlight Qt](https://github.com/moonlight-stream/moonlight-qt). Run a game on your desktop PC and play it on a laptop or Windows tablet. If you use [Moonbeam Android](https://github.com/waw1w1/moonbeam-android), you’ll recognize Super Screen and the in-stream controls.

## Downloads

**For 64-bit Windows 10 or later, [download the universal installer](https://github.com/waw1w1/moonlight-windows/releases/latest/download/MoonbeamSetup.exe).** Choose the installation folder on the first screen. The installer detects your processor automatically.

| Device | Download |
| --- | --- |
| Intel or AMD Windows PC | [Windows x64 ZIP](https://github.com/waw1w1/moonlight-windows/releases/latest/download/Moonbeam-Windows-x64.zip) |
| Snapdragon or other Arm Windows PC | [Windows ARM64 ZIP](https://github.com/waw1w1/moonlight-windows/releases/latest/download/Moonbeam-Windows-arm64.zip) |
| Linux x86_64 | [AppImage](https://github.com/waw1w1/moonlight-windows/releases/latest/download/Moonbeam-Linux-x86_64.AppImage) |
| Steam Link hardware | [Steam Link ZIP](https://github.com/waw1w1/moonlight-windows/releases/latest/download/Moonbeam-SteamLink.zip) |

For a Windows ZIP, extract the entire archive and run `Moonbeam.exe`. To keep settings with the app, rename `portable.dat.inactive` to `portable.dat` and launch from that writable folder. Keep the folder private because it contains pairing data.

## Quick start

1. **Set up the host.** Install [Sunbeam](https://github.com/waw1w1/sunbeam/releases) on the PC that runs your games. Include the virtual display driver for Super Screen. On that PC, open the [Sunbeam dashboard](https://localhost:47990) and create an account.
2. **Find your PC.** Open Moonbeam on the second device. Connect both devices to the same local network for pairing. If your PC doesn’t appear, add its local IP address manually.
3. **Pair and connect.** Select the PC and enter the code shown by Moonbeam on Sunbeam’s **PIN** page. Return to Moonbeam and select **Connect to desktop**.
4. **Adjust a live stream.** Tap the floating button or press **Ctrl + Alt + Shift + M** to change picture settings, switch input modes or check latency on the Status page.

> Upgrading an installed copy? Close Moonbeam and install over the existing version under the same Windows account to keep your settings and pairings.

## Features

### 🖥️ Super Screen

Streaming from a widescreen monitor to a 4:3 tablet? Open Super Screen in the host menu and match the client display. Sunbeam creates a desktop that fills the tablet without stretching text or icons.

You can also match the host display or save a custom size for each PC. Use the Picture tab during a stream to apply a desktop change immediately. Choose **Apply and reconnect** for changes to video resolution, target frame rate or codec.

### 🎞️ Picture quality and frame pacing

Select Lowest latency, Balanced, Cap FPS or Smoothest video under Frame pacing. When the requested rate matches the client display, Cap FPS negotiates video one frame per second below it and keeps the requested desktop refresh rate.

Moonbeam supports hardware H.264, HEVC and AV1 decoding, HDR, and 4:4:4 video. Available combinations depend on the host encoder and client decoder. Audio can use stereo, 5.1 or 7.1 channels. Turn on **Allow system audio effects** in Sound to allow WASAPI endpoint enhancements. Turning it off requests a raw stream. Changes made in the stream overlay take effect on reconnect.

The frame-rate list uses the selected display’s supported refresh rates. Enable **Unlock additional frame rates** to show 90 and 120 FPS on slower screens. Turning it off selects the nearest available rate at or below the current setting. The picture tab applies changes on reconnect.

### 🎮 Controls

Use a touchscreen, keyboard and mouse, or physical gamepad. Tap the floating button, press **Ctrl + Alt + Shift + M**, or hold **LB + RB + Back** to open the stream controls. Switch direct touch or desktop mouse mode in the Input tab, or enable the on-screen gamepad. Move controls or resize them with a pinch or the mouse wheel. The editor supports undo, restore defaults and save. In Interface and advanced, you can change the overlay shortcuts to **F8** or **LB + RB + Start**.

Tap the video with three fingers to show or dismiss the Windows on-screen keyboard. In trackpad mode, scroll horizontally or vertically with two fingers. Pinch to send Ctrl plus scroll to the remote application. The End tab lets you switch to an always-on-top picture-in-picture window. In Interface and Advanced settings, enable automatic picture in picture to shrink the stream when switching apps. It is off by default and is suspended while editing the on-screen gamepad layout. Click the small video window or press Enter there to return to the original size.

On Windows devices with a supported built-in vibration motor, the on-screen controller can play game rumble. You can also route rumble to the device when the physical gamepad cannot vibrate, with adjustable strength from 0 to 200%.

On a Windows tablet with an accelerometer or gyroscope, enable **Use device motion sensors when the gamepad has none** to send motion for the first player. The client follows the screen orientation and the host’s requested report rate. Motion pauses while using the control island, layout editor or picture-in-picture window.

On hosts with native pen support, the Windows client forwards pen and eraser tips, barrel buttons, hover, pressure and tilt. Other hosts receive mouse input. Windows touch contact size is forwarded when the driver reports it. The on-screen keyboard also sends committed IME text, including Chinese.

By default a new profile uses 720p at 60 FPS, a 7% stick dead zone, right-stick scrolling, and trackpad-style touch. Under **Gamepad**, the Xbox USB driver handles compatible devices that Windows has not claimed. Enable the second option to prefer it for recognized Xbox devices as well. Changes apply on the next stream and do not install a Windows driver.

Settings follow the Android categories. Each reference setting shows its description and when it takes effect. Search by category, option or description. Back closes an open editor, then clears the search before returning to the home screen.

### Desktop updates

On compatible Sunbeam hosts, Moonbeam can update just the parts of the desktop that change. It keeps the last complete picture when a fragment is missing. New video frames never wait for a repair. The client negotiates this automatically over encrypted control V2. SDR supports versions 1–4. HDR10 requires version 4 and a compatible 10-bit display path. Other configurations keep using regular video.

### Microphone sharing

In the floating control island, open **Status → Share microphone**. Sharing is off by default. The Sunbeam host needs VB-CABLE. In your host chat app, use the system default microphone if Sunbeam switches it automatically, or select **CABLE Output**. Keep your usual speakers or headphones.

The client waits for the host to confirm its audio route before recording. Leaving the stream window, entering picture-in-picture or disconnecting stops sharing. Returning to the window leaves it off. To request sharing on each new connection, enable **Settings → Sound → Share this PC's microphone on new streams**.

### 📊 Stream diagnostics

The Status tab shows host processing, network round-trip time, decode time and frame interval history. A static desktop can show zero video FPS. Local updates are counted separately. The receive rate includes video, audio and control traffic, including repairs. When you pin the readings, **Include receive rate** controls whether it appears in the corner.

With compatible Sunbeam hosts, Moonbeam can request missing video packets and report receive, decode and render statistics every second. Host packet diagnostics and client frame loss describe different stages of the stream.

## Host compatibility

| Feature | Sunshine | Sunbeam |
| --- | :---: | :---: |
| Game and desktop streaming, keyboard, mouse and gamepads | ✅ | ✅ |
| Live client statistics | ✅ | ✅ |
| Super Screen, packet repair and joint diagnostics | — | Requires the corresponding host capability |
| Lossless desktop updates | — | Requires encrypted control V2 and compatible rendering |
| Microphone sharing | — | Requires encrypted control V2, Stream Assist v1 and VB-CABLE |

Compatible NVIDIA GameStream hosts also support basic streaming. Super Screen requires a virtual display driver. If it is enabled for a host that no longer advertises it, turn it off in the host menu before connecting.

## Build from source

1. Check out the desired revision and run `git submodule update --init --recursive`.
2. Install the Visual Studio desktop C++ tools, Windows SDK, Qt for MSVC and 7-Zip. Run `.\setup-deps.ps1` in PowerShell to fetch native dependencies.
3. From the repository root in an x64 Qt command environment, run `scripts\build-arch.bat Release`. Repeat with the ARM64 cross-build Qt environment.
4. After both architectures build, run `scripts\generate-bundle.bat Release`. Find the universal installer at `build/installer-Release/MoonbeamSetup-*.exe`. For an x64-only build, use `scripts\generate-bundle.bat Release x64` to package that architecture. See the [Windows workflow](.github/workflows/build-win-mac.yml) for tool versions and commands.

Use `moonbeam.pro` for cross-platform builds. The packaging scripts for Linux AppImage, Steam Link and macOS are `scripts/build-appimage.sh`, `scripts/build-steamlink-app.sh` and `scripts/generate-dmg.sh`, respectively.

Windows setup also verifies and extracts the pinned zlib source for local updates. Linux builds with this feature need zlib development headers. See the [protocol tests](tests/sunbeam/README.md) for local checks and optional integration with Sunbeam.

## Credits

Thanks to the authors and contributors of [Moonlight Qt](https://github.com/moonlight-stream/moonlight-qt), [Moonbeam Android](https://github.com/waw1w1/moonbeam-android), moonlight-common-c and Sunshine.

## License

Moonbeam is distributed under the [GNU General Public License v3](LICENSE). Third-party components retain their respective licenses.
