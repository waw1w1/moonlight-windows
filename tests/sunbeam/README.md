# Sunbeam protocol checks

Run on Linux with the common-c submodules, qmake6, make, a C11 and C++17 compiler, pkg-config and the OpenSSL, SDL2 and zlib development packages. The script uses loopback and an SDL dummy microphone. It needs no account, recording device or live stream.

```sh
git submodule update --init --recursive
tests/sunbeam/run.sh
```

To reuse a local debug build, point `COMMON_C_LIBRARY` at its current `moonlight-common-c/libmoonlight-common-c.a`. Rebuild that target first after changes to common-c. If omitted, the script builds just that library in a temporary directory. It does not rebuild the application.

## Optional renderer checks

Set `APP_BUILD_DIR` to the app directory of an up-to-date Linux qmake debug build with FFmpeg and SDL2. The test links the existing application objects and uses a dummy SDL window. It checks that UI redraws work with no local update receiver and that a failed YUV upload cannot confirm a stale texture. The 4K horizontal and vertical strip case runs in the default decoder tests.

```sh
APP_BUILD_DIR=../build/app COMMON_C_LIBRARY=../build/moonlight-common-c/libmoonlight-common-c.a tests/sunbeam/run.sh
```

## Optional cross-repository checks

Use either or both local checkouts. The Android check needs a JDK with the compiler module and `kotlinc` on PATH. The Sunbeam check additionally needs C++20 and Boost headers. Tested with [Moonbeam Android 0c7c14d](https://github.com/waw1w1/moonbeam-android/tree/0c7c14de53b31d97939e835b3fdd94d8c4da15a8) and [Sunbeam 28fd67c](https://github.com/waw1w1/sunbeam/tree/28fd67cbbb72e170e0daf6c9b1e6cb245afa47f9).

```sh
ANDROID_DIR=../moonbeam-android SUNBEAM_DIR=../sunbeam tests/sunbeam/run.sh
```

| Check | What runs |
| --- | --- |
| `control.c` | The common-c control path with encrypted ENet loopback and authenticated inbound fixtures. Checks message types 0x5510–0x5519, field order, channels, retry delivery, idle reporting and compatibility gates. |
| `feedback.c` | The RTP queue with timed gaps, parity, reorder, retry, sequence wrap and network reports. |
| `microphone.cpp` | Server capability combinations, 20 ms audio blocks, host approval and refusal, interrupted sends and cleanup alongside playback. |
| `localupdate.cpp`, `localreceiver.cpp` | V1–V4 decoding, SDR and HDR10, fragments, references, successful display before acknowledgement, stale retries, missing bases, presentation failures and reconnects. |
| `ANDROID_DIR` | Compiles the checkout's Java image decoders and isolates its Kotlin ImaBlock encoder from Android audio APIs. Compares region checksums for 37 snapshots and the full contents of 256 audio packets. |
| `SUNBEAM_DIR` | Runs the host encoder and update channel with synthetic desktop changes. Drops fragments, verifies selective repairs and parity recovery, then checks that a reset restores video. Covers V2–V4 SDR and V4 HDR. |

## On Windows hardware

- Connect to a compatible Sunbeam host, move a cursor on a still desktop, then play a video. Watch the separate update and video rates and check that the old cursor disappears. Try resizing, moving between displays and changing HDR mode. A path without compatible HDR output should stay on ordinary video.
- With VB-CABLE on the host, select **CABLE Output** in an input meter. Confirm silence until sharing is enabled and the host is ready. Check that focus loss, picture-in-picture and disconnect stop capture.
- Connect to an older Sunshine host. Check normal streaming and keyboard input, with microphone sharing unavailable.
