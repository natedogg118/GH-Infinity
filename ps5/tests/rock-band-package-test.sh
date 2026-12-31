#!/bin/bash
# rock-band-package-test.sh <package>: builds the importer for this computer and runs rock-band-package-test.cpp with it.
# LAUNCHER: the RecompLauncher tree with ps5/import/recomp_launcher.patch. REXGLUE_SDK: the SDK (for stb).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); game=$(cd "$here/../.." && pwd); L=${LAUNCHER:-$game/recomp_launcher}
SDK=${REXGLUE_SDK:-$game/../rexglue-sdk}; out=${OUT:-$(mktemp -d)}; mkdir -p "$out/o"
inc="-I$game/ps5/import/compat -I$L -I$L/include -I$L/src -I$L/src/core -I$L/src/services -I$L/modules/guitar_hero -I$game/launcher -I$game/src -I$game/res -I$L/thirdparty/stb -I$SDK/thirdparty/stb -I$L/thirdparty/meshoptimizer -I$L/thirdparty/dr_libs -I$L/thirdparty/opus/include"
src=$(ls "$L"/modules/guitar_hero/*.cpp | grep -vE '/page_|character_preview|drum_ai|gh_options|guitar_hero/guitar_hero\.cpp|guitar_hero/highway\.cpp|highway_render|highway_scene|gem_profiles')
src="$src $L/src/services/iso.cpp $L/src/services/dlc.cpp $L/thirdparty/meshoptimizer/simplifier.cpp $L/thirdparty/meshoptimizer/allocator.cpp $game/ps5/import/compat/windows.cpp"
export out inc L
printf '%s\n' $src | xargs -P 8 -n 1 sh -c 'o=$out/o/$(basename $1).o; [ "$o" -nt $1 ] || clang++ -std=c++23 -O1 -w -include optional -include cstring -include windows.h $inc -c $1 -o $o' _
ls "$L"/thirdparty/opus/{src,celt,silk}/*.c | xargs -P 8 -n 1 sh -c 'o=$out/o/opus_$(basename $1).o; [ "$o" -nt $1 ] || clang -O2 -w -DOPUS_BUILD -DUSE_ALLOCA -DHAVE_LRINTF -DHAVE_LRINT -I$L/thirdparty/opus/include -I$L/thirdparty/opus/celt -I$L/thirdparty/opus/silk -c $1 -o $o' _
clang++ -std=c++23 -O1 -g -Wall -D__PROSPERO__ -I"$game/src" -c "$game/src/song_manager.cpp" -o "$out/o/song_manager.o" 2>"$out/manager.txt" || { cat "$out/manager.txt"; exit 1; }
clang++ -std=c++23 -O1 -w -include optional -include cstring -include windows.h $inc -c "$game/src/ps5/song_import.cpp" -o "$out/o/ghwor_song_import.o"
clang++ -std=c++23 -O1 -Wall -I"$game/src" -c "$here/rock-band-package-test.cpp" -o "$out/o/test.o"
clang++ -o "$out/test" "$out"/o/*.o
"$out/test" "$1" "$out/run"
