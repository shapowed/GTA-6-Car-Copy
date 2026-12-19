#!/bin/sh
# Builds CarCopy.asi and QuickTeleport.asi into dist/ (Windows x64 DLLs) with Zig's clang.
# Needs: zig (or `pip install ziglang`, used as `python3 -m ziglang`), and a checkout of Kerosene
# (https://github.com/ACDevkit/Kerosene, MIT) for the addon header and the ViceHook SDK: KEROSENE=/path/to/Kerosene
set -e
KEROSENE=${KEROSENE:-../Kerosene}
ZIG=${ZIG:-"python3 -m ziglang"}
mkdir -p dist build
$ZIG dlltool -m i386:x86-64 -d "$KEROSENE/sdk/vicehook/ViceHook.def" -l build/libvicehook.a
for a in "car-copy/car_copy.cpp CarCopy.asi" "quick-teleport/quick_teleport.cpp QuickTeleport.asi"; do
    set -- $a
    $ZIG c++ -target x86_64-windows-gnu -shared -O2 -std=c++20 -I"$KEROSENE/include" -I"$KEROSENE/sdk/vicehook/inc" \
        "$1" build/libvicehook.a -luser32 -o "dist/$2"
    echo "built dist/$2"
done
