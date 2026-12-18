#!/usr/bin/env bash
set -e
cd "$(dirname "$0")"

case "$MSYSTEM" in
    MINGW64) bits=64 ;;
    MINGW32) bits=32 ;;
    *)
        echo "Run this from the MSYS2 MINGW64 shell (64-bit) or the MSYS2 MINGW32 shell (32-bit)."
        exit 1
        ;;
esac

flags="-O2 -Wall -D_WIN32_WINNT=0x0601"
libs="-lcomctl32 -lgdi32 -luser32 -lshell32 -ladvapi32"

mkdir -p build

gcc $flags -s -static -shared -o speedhack$bits.dll dll.c -Wl,--kill-at
gcc $flags -s -static -municode -o speedhack$bits.exe injector.c
gcc $flags -s -static -o ticktest$bits.exe ticktest.c

windres gui.rc -O coff -o build/gui$bits.res
gcc $flags -c -o build/gui$bits.o gui.c
g++ $flags -std=c++17 -c -o build/rx$bits.o rx.cpp
g++ -static -s -mwindows -municode -o speedhack${bits}gui.exe build/gui$bits.o build/rx$bits.o build/gui$bits.res $libs

echo "Built $bits-bit: speedhack${bits}gui.exe and speedhack$bits.dll (keep them in the same folder)."
