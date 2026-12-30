#!/usr/bin/env bash
# Gets and builds what the port needs, beside this repository, at the revisions that the port was made with (docs/BUILDING.md).
#   ps5/setup.sh source    the launcher's importer and the ReXGlue SDK, each with this port's changes
#   ps5/setup.sh driver    the PS5 toolkits and the Vulkan driver (LLVM 18, without llvm-config-20: a long build)
# Run it again after a stop: finished steps are left as they are.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); parent=$(dirname "$root")
sdk_revision=31c6649f311f77e6ab456992d7ecaaac42e32109

get() {  # <folder> <address> <revision>
  [[ -d $1/.git ]] || git clone -q --filter=blob:none "$2" "$1"
  [[ $(git -C "$1" rev-parse HEAD) == "$3"* ]] || git -C "$1" checkout -q "$3"
  echo "$(basename "$1") $(git -C "$1" rev-parse HEAD)"
}
patched() {  # <folder> <patch>
  local mark sum
  mark=$(git -C "$1" rev-parse --absolute-git-dir)/gh-infinity-patch; sum=$(sha256sum "$2" | cut -d' ' -f1)
  if [[ -f $mark ]]; then
    [[ $(<"$mark") == "$sum" ]] || { echo "setup.sh: $1 has an older version of ${2##*/}: undo your copy's changes first" >&2; exit 1; }
    return
  fi
  git -C "$1" apply --whitespace=nowarn "$2"; echo "$sum" > "$mark"; echo "applied ${2##*/}"
}

case ${1:-} in
  source)
    git -C "$root" submodule update -q --init recomp_launcher native_x_renderer
    git -C "$root/recomp_launcher" submodule update -q --init --recursive
    patched "$root/recomp_launcher" "$root/ps5/import/recomp_launcher.patch"
    get "$parent/rexglue-sdk" https://github.com/ElGuslml/rexglue-sdk.git "$sdk_revision"
    git -C "$parent/rexglue-sdk" submodule update -q --init --recursive
    patched "$parent/rexglue-sdk" "$root/ps5/sdk/rexglue-sdk.patch" ;;
  driver)
    if command -v llvm-config-20 > /dev/null; then echo "setup.sh: the driver needs a machine without llvm-config-20" >&2; exit 2; fi
    get "$parent/PS5_PayloadSDK" https://github.com/mihawk-99/PS5_PayloadSDK.git b5efad528e0ac1b8289f39d72a0e890ff68ff0a6
    get "$parent/PS5_Vulkan" https://github.com/mihawk-99/PS5_Vulkan.git 252bf912a745e3566a93b69b098bdc8ec4048837
    get "$parent/PS5_VulkanTemplate" https://github.com/mihawk-99/PS5_VulkanTemplate.git 91179df760df1e6c6f2d4d172bc435319d79ff3c
    get "$parent/PS5_Mesa" https://github.com/mihawk-99/PS5_Mesa.git 47e9eb61ee7e1112194557e1e047178562827bc6
    for r in PS5_PayloadSDK PS5_Vulkan; do git -C "$parent/$r" submodule update -q --init --recursive; done
    # It ends with an error while no console's address is set, which a build does not need: what counts is that the parts are there.
    bash "$parent/PS5_VulkanTemplate/ps5/tools/bootstrap.sh" || true
    for f in PS5_Vulkan/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a PS5_Vulkan/build/host/ps5-native-tool PS5_Vulkan/runtime/libc.prx \
        PS5_VulkanTemplate/.deps/native/ps5-payload-sdk/toolchain/prospero.cmake; do
      [[ -e $parent/$f ]] || { echo "setup.sh: $f was not built: see the messages above" >&2; exit 1; }
    done
    [[ -e $parent/radv-patched ]] || bash "$root/ps5/driver/build.sh" "$parent/PS5_Vulkan/.deps/work" "$parent/PS5_Vulkan" "$parent/radv-patched" ;;
  *) echo "usage: ps5/setup.sh source | driver" >&2; exit 2 ;;
esac
