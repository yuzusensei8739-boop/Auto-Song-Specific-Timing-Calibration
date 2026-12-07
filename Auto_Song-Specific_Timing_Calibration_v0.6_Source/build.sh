#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

gcc_cmd="${CC:-gcc}"
linker="${LD:-ld}"
common=(-mabi=ms -mno-red-zone -ffreestanding -fno-stack-protector
        -fno-ident -fno-asynchronous-unwind-tables -fno-unwind-tables)
build_dir=build
mod_dir='dist/DIVA Auto Timing'
mkdir -p "$build_dir" "$mod_dir"

# The stubs generate Windows import libraries. These temporary DLLs
# are build intermediates. The mod loads the real Windows system DLLs.
for library in kernel32 user32; do
    "$gcc_cmd" "${common[@]}" -c "imports/$library.c" -o "$build_dir/$library.o"
    "$linker" -mi386pep --dll --entry 0 \
        --out-implib "$build_dir/$library.a" -o "$build_dir/$library.dll" \
        "$build_dir/$library.o" "imports/$library.def"
done

"$gcc_cmd" "${common[@]}" -O2 -Wall -Wextra -Werror -c auto_timing.c -o "$build_dir/auto_timing.o"
"$linker" -mi386pep --dll --entry 0 --no-insert-timestamp --disable-auto-import \
    -o "$build_dir/DivaAutoTiming.dll" "$build_dir/auto_timing.o" auto_timing.def \
    "$build_dir/kernel32.a" "$build_dir/user32.a"

cp "$build_dir/DivaAutoTiming.dll" "$mod_dir/AutoSongSpecificTimingCalibration.dll"
cp config.toml "$mod_dir/config.toml"
printf 'Built %s\n' "$mod_dir/AutoSongSpecificTimingCalibration.dll"
