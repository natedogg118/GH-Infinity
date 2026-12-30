#!/usr/bin/env bash
# Makes the player's package from a finished build: make-release.sh <version, for example 1.0.0> [output folder]
# It holds only the files named here, so no file of the game can get in. Needs Pillow, numpy and etcpak for the tile's background.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); version=$1; out=${2:-$root/out/release}
app=$root/out/build/ps5/dist/PPSA99883; sdk=${REXSDK_DIR:-$root/../rexglue-sdk}; mesa=$root/../PS5_Mesa
stage=$out/stage; name=GH-Infinity-PS5-v$version
[[ ! -e $stage ]] || { echo "make-release.sh: $stage exists: move it away first" >&2; exit 2; }
t=$stage/homebrew/PPSA99883; mkdir -p "$t"/{sce_sys,sce_module,phone,highway,licenses}
cp "$app/eboot.bin" "$t/"; cp "$app/sce_module/libc.prx" "$t/sce_module/"
cp "$app/sce_sys/param.json" "$root/ps5/sce_sys/icon0.png" "$root/ps5/sce_sys/pic0.png" "$t/sce_sys/"
python3 "$root/ps5/pic0dds.py" "$root/ps5/sce_sys/pic0.png" "$t/sce_sys/pic0.dds"
cp "$root"/ps5/phone/* "$t/phone/"; cp "$root"/ps5/highway/*.bin "$t/highway/"
cp "$root/ps5/menus/menus.patch" "$root/ps5/ps5-env.example.txt" "$t/"
cp "$root"/{LICENSE,ADDITIONAL-TERMS.md,AUTHORS.md,CREDITS.md,THIRD_PARTY_NOTICES.md} "$t/"
cp "$root"/ps5/licenses/* "$t/licenses/"; cp "$sdk/LICENSE" "$t/licenses/ReXGlue.txt"
license() { [[ -f $2 ]] || { echo "make-release.sh: no licence at $2" >&2; exit 1; }; cp "$2" "$t/licenses/$1.txt"; }
for m in FFmpeg:COPYING.LGPLv2.1 imgui:LICENSE.txt sdl3:LICENSE.txt spdlog:LICENSE tomlplusplus:LICENSE xxHash:LICENSE simde:COPYING \
    libmspack:libmspack/COPYING.LIB excrypt:LICENSE glslang:LICENSE.txt Vulkan-Headers:LICENSE.md VulkanMemoryAllocator:LICENSE.txt; do
  license "${m%%:*}" "$sdk/thirdparty/${m%%:*}/${m#*:}"
done
license GXNovaLauncher "$root/recomp_launcher/LICENSE"; license Mesa "$mesa/docs/license.rst"
license PS5_Vulkan "$root/../PS5_Vulkan/LICENSE"; license PS5_PayloadSDK "$root/../PS5_PayloadSDK/LICENSE"
cp "$root/ps5/INSTALL.txt" "$stage/"
(cd "$t" && find . -type f ! -name SHA256SUMS | sort | xargs sha256sum > SHA256SUMS)
if find "$stage" -type f \( -name '*.xen' -o -name '*.xex' -o -name '*.iso' -o -name '*.fsb*' \) | grep .; then echo "make-release.sh: a file of the game" >&2; exit 1; fi
(cd "$stage" && rm -f "../$name.zip" && zip -qrX "../$name.zip" .)
(cd "$out" && sha256sum "$name.zip" > "$name.zip.sha256"; ls -l "$name.zip"; cat "$name.zip.sha256")
