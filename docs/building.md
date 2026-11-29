# Building

The game core (`app/core/`) is plain C99 with no hardware access. It builds and runs its tests on a PC with any C compiler and GNU make. The M1 app (`app/m1/`) adds the screens and controls on top of it.

| Folder | What it holds |
| --- | --- |
| `app/core/` | Battle formulas, hero progress, battles, save format, the asset pack reader, frame drawing |
| `data/` | Generated balance tables (`forge_tables.h`) and constants (`forge_ids.h`). Do not edit by hand. |
| `tests/` | Tests for the formulas, the game logic, a full Flight 1 balance run, and the pack reader |
| `app/m1/` | The M1 app: title, scenes, battles and saves, on the firmware's app functions |
| `tools/packinfo.c` | Checks an asset pack, lists its contents and renders a scene to an image |
| `tools/m1host/` | Runs the M1 app on a PC, for testing |

## Run the tests

### Windows (PowerShell)

Install [MSYS2](https://www.msys2.org/), then in the MSYS2 UCRT64 shell install a compiler and make:

```bash
pacman -S --needed make mingw-w64-ucrt-x86_64-gcc
```

Add MSYS2's `ucrt64\bin` and `usr\bin` folders to your `PATH`, then in PowerShell:

```powershell
make test
```

### Linux / macOS (bash)

Install a C compiler and make (on Debian or Ubuntu: `sudo apt install build-essential`; on macOS: `xcode-select --install`), then:

```bash
make test
```

Each test prints its number of checks and failures; `make test` stops at the first failing test. `make clean` removes the `build/` folder. `make BUILD=<folder> test` builds somewhere else.

## Check an asset pack

The pictures and text are in an asset pack (`docs/pack-format.md`), published with each release. `packinfo` checks one and lists what is in it.

### Windows (PowerShell)

```powershell
make packinfo
.\build\packinfo.exe forge-m1.pak
.\build\packinfo.exe forge-m1.pak render 0 scene0.pbm
```

### Linux / macOS (bash)

```bash
make packinfo
./build/packinfo forge-m1.pak
./build/packinfo forge-m1.pak render 0 scene0.pbm
```

`render` draws a scene's picture, at its first pan position and light, to a PBM image.

## Build the M1 app

The app (`app/m1/forge_m1.c` plus the game core) builds into `forge-m1.m1app` with the ARM GCC toolchain and the [M1 app SDK](https://github.com/bedge117/m1-sdk). The SDK is not included in this repository; clone it next to this one. The app uses only functions the firmware exports to apps.

### Windows (PowerShell)

Install the [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) (the `arm-none-eabi` build for Windows) and add its `bin` folder to your `PATH`. With make from MSYS2 (see above):

```powershell
git clone https://github.com/bedge117/m1-sdk ..\m1-sdk
make m1 M1_SDK=../m1-sdk
```

### Linux / macOS (bash)

Install the toolchain (on Debian or Ubuntu: `sudo apt install gcc-arm-none-eabi`; on macOS: `brew install --cask gcc-arm-embedded`), then:

```bash
git clone https://github.com/bedge117/m1-sdk ../m1-sdk
make m1 M1_SDK=../m1-sdk
```

The app is written to `build/forge-m1.m1app`.

## Install on the M1

The M1 needs firmware with the external app loader, such as [Hapax](https://github.com/hapaxx11/M1). Copy two files to the M1's SD card:

| File | Goes to |
| --- | --- |
| `forge-m1.m1app` | `apps/` |
| `forge-m1.pak` | `apps/forge-m1/` |

The game appears under **Apps**. It keeps its save in `apps/forge-m1/save.bin`; delete that file to start over. If the pack is missing or does not match the app, the game shows an error screen and BACK quits.

### Windows (PowerShell)

With the SD card mounted as `E:`:

```powershell
New-Item -ItemType Directory -Force E:\apps\forge-m1
Copy-Item build\forge-m1.m1app E:\apps\
Copy-Item forge-m1.pak E:\apps\forge-m1\
```

### Linux / macOS (bash)

With the SD card mounted at `/media/$USER/M1` (on macOS, `/Volumes/M1`):

```bash
mkdir -p /media/$USER/M1/apps/forge-m1
cp build/forge-m1.m1app /media/$USER/M1/apps/
cp forge-m1.pak /media/$USER/M1/apps/forge-m1/
```

## Run the app on a PC

`m1host` (`tools/m1host/m1host.c`) builds the same app for a PC, on a stand-in for the firmware functions it uses. It plays the app with a scripted or random button sequence and can save each screen as a PBM image. It needs the M1 app SDK (for its header) and three u8g2 fonts, `4x6.bdf`, `6x10.bdf` and `10x20.bdf`, from the [u8g2 repository](https://github.com/olikraus/u8g2/tree/master/tools/font/bdf), in one folder.

Make a folder standing in for the SD card, with the pack at `apps/forge-m1/forge-m1.pak`. Buttons are `U D L R`, `O` (OK) and `B` (BACK); `.` is a poll with no button.

### Windows (PowerShell)

```powershell
make m1host M1_SDK=../m1-sdk
New-Item -ItemType Directory -Force sd\apps\forge-m1, shots
Copy-Item forge-m1.pak sd\apps\forge-m1\
.\build\m1host.exe --sd sd --fonts fonts --keys "O.....O" --random 1 --steps 20000 --shots shots --every 50
```

### Linux / macOS (bash)

```bash
make m1host M1_SDK=../m1-sdk
mkdir -p sd/apps/forge-m1 shots
cp forge-m1.pak sd/apps/forge-m1/
./build/m1host --sd sd --fonts fonts --keys "O.....O" --random 1 --steps 20000 --shots shots --every 50
```

On Linux and macOS, `make m1host HOST_SANITIZE="-g -fsanitize=address,undefined"` adds memory and undefined-behavior checks.
