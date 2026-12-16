#!/usr/bin/env bash
# Run from a Linux checkout with the common-c submodules initialized.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
cd "$root"
build=$(mktemp -d)
trap 'rm -rf -- "$build"' EXIT
native=moonlight-common-c/moonlight-common-c
suite=tests/sunbeam
video=app/streaming/video
cc=${CC:-cc}
cxx=${CXX:-c++}

# Reuse the project's debug library when the caller already built it.
if [[ -z ${COMMON_C_LIBRARY:-} ]]; then
    (
        cd "$build"
        "${QMAKE:-qmake6}" "$root/moonlight-common-c/moonlight-common-c.pro"
        make -s -j"${JOBS:-4}" debug
    )
    COMMON_C_LIBRARY="$build/libmoonlight-common-c.a"
fi
for test in control feedback; do
    "$cc" -std=gnu11 -Wall -Wextra -Wno-unused-parameter -DHAS_SOCKLEN_T -DLC_DEBUG -D_REENTRANT \
        -I"$native/enet/include" -I"$native/src" -I"$native/nanors" -I"$native/nanors/deps" \
        -I"$native/nanors/deps/obl" "$suite/$test.c" "$COMMON_C_LIBRARY" \
        -lssl -lcrypto -pthread -o "$build/$test"
    "$build/$test"
done

flags=(-Wall -Wextra -Iapp -I"$native/src")
# shellcheck disable=SC2046
"$cxx" -std=c++17 "${flags[@]}" -Werror $(pkg-config --cflags sdl2) \
    "$suite/microphone.cpp" app/streaming/audio/streammicrophone.cpp \
    $(pkg-config --libs sdl2) -o "$build/microphone"
"$build/microphone"

# Link the same receiver objects into the isolated tests and the host fixture.
for unit in localupdate localreceiver; do
    "$cxx" -std=c++17 "${flags[@]}" -Werror -pthread -c "$video/$unit.cpp" -o "$build/$unit.o"
done
"$cxx" -std=c++17 "${flags[@]}" -Werror "$suite/localupdate.cpp" "$build/localupdate.o" -lz -o "$build/localupdate"
"$build/localupdate"
objects=("$build/localupdate.o" "$build/localreceiver.o")
"$cxx" -std=c++17 "${flags[@]}" -Werror "$suite/localreceiver.cpp" "${objects[@]}" -pthread -lz -o "$build/localreceiver"
"$build/localreceiver"

if [[ -n ${SUNBEAM_DIR:-} ]]; then
    "$cxx" -std=c++20 "${flags[@]}" -I"$SUNBEAM_DIR" -I"$SUNBEAM_DIR/src" \
        "$suite/host.cpp" "${objects[@]}" -pthread -lz -o "$build/host"
    "$build/host"
fi

if [[ -n ${ANDROID_DIR:-} ]]; then
    java_src="$ANDROID_DIR/app/src/main/java/com/limelight"
    "$cxx" -std=c++17 "${flags[@]}" -Werror "$suite/android.cpp" "$build/localupdate.o" -lz -o "$build/android"
    "$build/android" "$build/updates.bin" "$build/mic.bin" > "$build/windows.trace"
    # Compile only the pure Kotlin encoder, without Android recording APIs.
    {
        echo 'package com.limelight.binding.video'
        sed -n '/^import java.nio\./p; /^import kotlin.math.abs/p; /^internal class ImaBlock {/,/^}/p' \
            "$java_src/ui/stream/StreamMicrophone.kt"
    } > "$build/ImaBlock.kt"
    kotlinc "$build/ImaBlock.kt" -include-runtime -d "$build/mic.jar"
    java -m jdk.compiler/com.sun.tools.javac.Main -cp "$build/mic.jar" -d "$build" \
        "$java_src/binding/video/"{LocalUpdatePacket,AdaptiveUpdate,AdaptiveImage}.java "$suite/AndroidReference.java"
    java -cp "$build:$build/mic.jar" com.limelight.binding.video.AndroidReference \
        "$build/updates.bin" "$build/mic.bin" > "$build/android.trace"
    diff -u "$build/android.trace" "$build/windows.trace"
    echo "Android OK: $(wc -l < "$build/android.trace") local updates, 256 microphone blocks"
fi

if [[ -n ${APP_BUILD_DIR:-} ]]; then
    make -s -C "$APP_BUILD_DIR" -f Makefile.Debug -f "$root/$suite/render.mk" \
        SUITE="$root/$suite" TEMP_BUILD="$build" check-render
fi
