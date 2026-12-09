<div align="center">
  <p><strong>English</strong> · <a href="README.zh-CN.md">简体中文</a></p>
  <img src="app/res/moonbeam.png" width="112" alt="Moonbeam">
  <h1>Moonbeam</h1>
  <p><strong>Play games and connect to your Windows desktop from another PC.</strong></p>
  <p>
    <img src="https://img.shields.io/badge/Desktop-Qt-0969DA" alt="Qt desktop client">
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

Moonbeam is a native Qt desktop client derived from [Moonlight Qt](https://github.com/moonlight-stream/moonlight-qt). Use [Sunbeam](https://github.com/waw1w1/sunbeam) on your Windows host to enable virtual displays, packet repair and client diagnostics.

## Quick start

1. Install [Sunbeam](https://github.com/waw1w1/sunbeam/releases) and its virtual display and HID drivers on the PC you want to use remotely. Create an account at [the host web interface](https://localhost:47990).
2. On the client PC, open Moonbeam. Keep both PCs on the same local network for pairing.
3. Select your host, or choose **Add host** and enter its local IP address. Choose **Pair**, then enter the displayed code on the host’s **PIN** page.
4. Choose **Connect to desktop**. If another application is running, select **Applications** below the notice to review it. To launch a published game directly, use `moonbeam stream <host> "<game name>"`. The host must publish a Desktop application for the desktop shortcut. If the application list fails to load, choose **Retry**. To unpair while keeping a saved host, choose **More → Unpair** and press the row again within four seconds.

If a saved PC is offline and supports Wake-on-LAN, choose **Wake PC**. Moonbeam waits up to 30 seconds for it to come online before offering another attempt.

## Features

### 🖥️ Super Screen

Open the host row and choose **More → Super Screen**. Match the host display, match the client display, or enter a custom size and refresh rate. Moonbeam saves a separate configuration for each paired PC. The desktop size and encoded video size are independent.

During a desktop session, open the floating controls and choose **Picture → Adjust picture settings → Super Screen** to apply a desktop mode immediately. Reconnect to negotiate a different video frame rate.

### 🎮 Input and session controls

Enable **Picture-in-Picture observer mode** in interface settings to watch the stream while the main window is minimized. Double-click the video to restore control.

Use a mouse, keyboard, touchscreen or controller. Open the stream controls with the floating button, **Ctrl + Alt + Shift + M** or **LB + RB + Back**. Use the **End** tab to disconnect or quit the host application. Quitting requires a second press and can discard unsaved progress.

On Windows, enable **Audio → Enable system equalizer support** to let the output device’s audio effects process the stream. Reconnect to apply the setting. Audio effects can increase playback latency.

The **Xbox 360/One USB gamepad driver** handles compatible USB interfaces and wireless receivers on Windows. Select **Override native Xbox gamepad support** to have Moonbeam read supported Xbox controllers through Windows Raw Input on the next connection.

Under **Controller**, choose **Always control mouse with touchpad** to use a controller touchpad as a mouse. You can also turn off **Allow use of gamepad motion sensors** to prevent the host from requesting gyroscope and accelerometer samples.

On Windows devices with a vibration motor, **Emulate rumble support with vibration** lets the device play rumble for the first gamepad. Devices with intensity control support 1–200%. For the full on-screen controller, use **Enable vibration**.

On devices with a built-in accelerometer or gyroscope, **Emulate gamepad motion sensor support** lets the first gamepad use those sensors when its own are unavailable.

In **Controls**, enable the on-screen controller and choose **Edit controller layout** to move or resize its sticks and buttons. The layout and opacity are saved locally. Under **Picture → Adjust picture settings**, select the resolution, frame rate, bitrate or codec. Choose **Apply and reconnect** to start using the new settings.

In **Video**, enable **Stretch video to full-screen** to fill a display with a different aspect ratio. You can also change this during a stream. In exclusive fullscreen, **Allow refresh rate reduction** lets balanced frame pacing choose a lower matching refresh rate.

The client requests limited-range video by default. To request full-range video on the next connection, enable **Force full range video (Experimental)** in the **Video** settings.

### 📊 Troubleshoot stream interruptions

The status page displays frame rates, host processing time, round-trip time, decode time and frame loss. A compatible Sunbeam host can retransmit missing video packets and receive one-second client reports over the encrypted control connection. Compare the host and client intervals when investigating a freeze.

To see the average decoding latency and negotiated codec when you disconnect, turn on **Show latency message after streaming** in settings. The message also includes hardware decoder time when available.

## Host compatibility

| Feature | Sunshine | Sunbeam |
| --- | :---: | :---: |
| Desktop and game streaming | ✅ | ✅ |
| Physical controller, keyboard, mouse and touch input | ✅ | ✅ |
| Super Screen with a virtual display driver | — | ✅ |
| On-demand video retransmission | — | ✅ |
| Client diagnostics reported to the host | — | ✅ |

Compatible NVIDIA GameStream hosts also support basic streaming. Moonbeam enables Sunbeam extensions when the host advertises the corresponding capability.

## Building

1. Clone this repository and run `git submodule update --init --recursive`. Repeat after updating your checkout.
2. On Windows, install the MSVC build of Qt and the Visual Studio C++ workload. The Windows CI configuration uses Qt 6.12.1. Run `.\setup-deps.ps1`, then open `moonbeam.pro` in Qt Creator and build **Release**. For distributable builds use `scripts\build-arch.bat` and `scripts\generate-bundle.bat` in a Qt command prompt. The Windows application is **Moonbeam.exe**.
3. On Linux, install Qt Quick Controls, Qt SVG, SDL2, SDL2_ttf, Opus, OpenSSL, FFmpeg and the development packages for your display backend. In a build directory run `qmake6 /path/to/moonbeam.pro` and `make -j release`, then start `app/moonbeam`. On macOS, install Qt and Xcode, run `python3 setup-deps.py`, then build the same qmake project.

## Credits

Thanks to the contributors to [Moonlight Qt](https://github.com/moonlight-stream/moonlight-qt), [moonlight-common-c](https://github.com/moonlight-stream/moonlight-common-c) and [Moonbeam Android](https://github.com/waw1w1/moonbeam-android). The desktop client adapts the Android fork’s Super Screen protocol, video repair implementation and interface design.

## License

Moonbeam follows the upstream [GNU General Public License v3](LICENSE). Third-party components retain their respective licenses.
