# The build machine for GH: Infinity (docs/BUILDING.md). Two images from one file:
#   docker build --target driver -t gh-infinity-driver ps5/docker    LLVM 18: the toolkits and the Vulkan driver
#   docker build --target port   -t gh-infinity-port   ps5/docker    and LLVM 20: the game
# The driver's build must not find llvm-config-20, so it has an image of its own.
FROM ubuntu:24.04 AS driver
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
  git ca-certificates curl wget rsync zstd xz-utils unzip zip xxd bc socat make cmake ninja-build pkg-config patch file \
  autoconf automake libtool gperf bison flex byacc nasm python3 python3-pip python3-numpy python3-pil python3-mako python3-yaml \
  python3-packaging glslang-tools spirv-tools build-essential libelf-dev libdrm-dev zlib1g-dev libzstd-dev libexpat1-dev \
  clang-18 clang lld-18 lld llvm llvm-18 llvm-18-dev libclang-18-dev libclang-cpp18-dev libclc-18-dev libllvmspirvlib-18-dev \
  clang-20 lld-20 libclang-rt-18-dev libclang-rt-20-dev libasound2-dev libpulse-dev libx11-dev libxext-dev libxrandr-dev \
  libxcursor-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev libx11-xcb-dev libudev-dev libdbus-1-dev \
  libstdc++-14-dev \
  && pip3 install --break-system-packages "meson>=1.4" && rm -rf /var/lib/apt/lists/*

FROM driver AS port
RUN apt-get update && apt-get install -y --no-install-recommends llvm-20 llvm-20-dev && rm -rf /var/lib/apt/lists/*
ENV LLVM_CONFIG=/usr/bin/llvm-config-20 PS5_CLANG=/usr/bin/clang-20
