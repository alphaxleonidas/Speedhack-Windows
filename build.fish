#!/usr/bin/env fish
set dir (realpath (dirname (status filename)))
cd $dir; or exit 1
mkdir -p $dir/out
set flags -O2 -s -static -D_WIN32_WINNT=0x0601 -Wall -Wextra
set cflags -O2 -D_WIN32_WINNT=0x0601 -Wall -Wextra
set guilibs -lcomctl32 -lgdi32 -luser32 -lshell32 -ladvapi32

x86_64-w64-mingw32-gcc $flags -shared -o $dir/out/speedhack64.dll $dir/dll.c -Wl,--kill-at; or exit 1
x86_64-w64-mingw32-gcc $flags -municode -o $dir/out/speedhack64.exe $dir/injector.c; or exit 1
i686-w64-mingw32-gcc $flags -shared -o $dir/out/speedhack32.dll $dir/dll.c -Wl,--kill-at; or exit 1
i686-w64-mingw32-gcc $flags -municode -o $dir/out/speedhack32.exe $dir/injector.c; or exit 1
x86_64-w64-mingw32-gcc $flags -o $dir/out/ticktest64.exe $dir/ticktest.c; or exit 1
i686-w64-mingw32-gcc $flags -o $dir/out/ticktest32.exe $dir/ticktest.c; or exit 1

for arch in 64 32
    switch $arch
        case 64
            set prefix x86_64-w64-mingw32
        case 32
            set prefix i686-w64-mingw32
    end
    $prefix-windres -O coff -o $dir/out/gui$arch.res $dir/gui.rc; or exit 1
    $prefix-gcc $cflags -c -o $dir/out/gui$arch.o $dir/gui.c; or exit 1
    $prefix-g++ $cflags -std=c++17 -c -o $dir/out/rx$arch.o $dir/rx.cpp; or exit 1
    $prefix-g++ -static -s -mwindows -municode -o $dir/out/speedhack"$arch"gui.exe $dir/out/gui$arch.o $dir/out/rx$arch.o $dir/out/gui$arch.res $guilibs; or exit 1
end

echo built $dir/out
