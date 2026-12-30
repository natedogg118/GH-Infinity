# Build GH: Infinity

You need x86-64 Linux with Docker, about 60 GB of free space, 16 GB of memory, and `default.xex` from **your own** disc. The build
translates that file to C++ on your computer. The generated code is the game's: never publish it (`.gitignore` leaves it out).

## 1. Get the source

```sh
mkdir gh-infinity && cd gh-infinity
git clone https://github.com/natedogg118/GH-Infinity.git
docker build --target driver -t gh-infinity-driver GH-Infinity/ps5/docker
docker build --target port -t gh-infinity-port GH-Infinity/ps5/docker
```

There are two images because the Vulkan driver needs LLVM 18 and must not find LLVM 20. The other projects go beside `GH-Infinity`, in the folder
`gh-infinity`. All commands below run in that folder.

## 2. Get and build the parts

```sh
docker run --rm -v "$PWD:/work" gh-infinity-port   bash -c 'git config --global --add safe.directory "*"; /work/GH-Infinity/ps5/setup.sh source'
docker run --rm -v "$PWD:/work" gh-infinity-driver bash -c 'git config --global --add safe.directory "*"; /work/GH-Infinity/ps5/setup.sh driver'
```

- `source` gets GXNova Launcher (only its importers are built) and the ReXGlue SDK, and applies `ps5/import/recomp_launcher.patch` and
  `ps5/sdk/rexglue-sdk.patch`.
- `driver` gets the PS5 toolkits and Mesa, builds the driver, and applies `ps5/driver/*.patch`. It is the longest step.

Each revision is fixed in `ps5/setup.sh`.

## 3. Add your game's program

Take `default.xex` out of your disc image, for example with [extract-xiso](https://github.com/XboxDev/extract-xiso), and put it in
`GH-Infinity/assets/`. Its CRC32 must be `62201F03`. The build needs no other file of the disc.

## 4. Build

```sh
docker run --rm -e BUILD_JOBS=8 -v "$PWD:/work" gh-infinity-port bash -c 'git config --global --add safe.directory "*"; /work/GH-Infinity/ps5/build.sh'
```

The title's folder is `GH-Infinity/out/build/ps5/dist/PPSA99883`. Use fewer jobs if the memory is not enough.

## 5. Make the package

```sh
docker run --rm -v "$PWD:/work" gh-infinity-port bash -c 'pip3 install --break-system-packages -q etcpak && git config --global --add safe.directory "*" && /work/GH-Infinity/ps5/make-release.sh 1.0.0'
```

`ps5/make-release.sh` copies only the files that it names, adds `menus.patch`, the pictures and the licences, and stops if it finds a file of the game.

## Change something

- `ps5/build-number.txt`, `ps5/sce_sys/param.json` (`contentVersion`) and `res/version.h` belong together. The link step checks it.
- `ps5/menus/menus.patch` has this port's menus as changes to the disc's files. `ps5/menus/make-patch.py` describes the format. Making a new one needs the
  disc's files and a finished set of changed ones.
- Tests that need no PS5: `ps5/tests/*.sh`.
- The code: [PS5.md](PS5.md) and [technical/](technical/README.md).
