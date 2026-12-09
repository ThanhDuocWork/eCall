# Docker cross-build for Raspberry Pi 4

This document explains how eCall is built on an x86_64 PC into binaries for a Raspberry Pi 4 (aarch64, Debian 13 trixie), and the Docker concepts behind it. For the build commands only, see [docker/README.md](../docker/README.md).

## 1. What Docker is

Docker packages a complete Linux userspace (OS libraries, compilers, tools) into an **image** and runs it in isolation on your machine as a **container**.

| Term | Meaning |
|---|---|
| Image | A read-only template (OS + tools), built from a `Dockerfile` with `docker build`. Here: `ecall-pi4`. |
| Container | A running instance of an image, created with `docker run`. Can be removed when done (`--rm`). |
| Dockerfile | The recipe that describes how to build an image. Stored in git, so the environment is reproducible. |
| Layer | Each `RUN`/`WORKDIR`... instruction creates a layer. Docker caches layers, so unchanged rebuilds are almost instant. |
| Bind-mount | Mounts a host directory inside the container; both sides see the same files. |

Containers are lighter than virtual machines: they share the host kernel and only isolate userspace (files, libraries, processes). They start in seconds and use far less disk.

```
Virtual machine:  [App] [Full guest OS + own kernel] [Hypervisor] [Host]
Container:        [App] [Debian libraries] ──shares host kernel──► [Host]
```

## 2. Why this project uses Docker

| | PC (Ubuntu 26.04) | Pi 4 (Debian 13 trixie) |
|---|---|---|
| glibc | 2.43 | 2.41 |
| gcc / libstdc++ | 15.2 | 14.2 |

Binaries built with the PC's own toolchain (including Ubuntu's `aarch64-linux-gnu` cross toolchain) require `GLIBC_2.43` / a newer `GLIBCXX`, and fail on the Pi with errors such as:

```
./ECallApp: /lib/aarch64-linux-gnu/libc.so.6: version `GLIBC_2.43' not found
```

The `ecall-pi4` image runs Debian trixie on the PC with the trixie cross compiler (gcc 14) and trixie arm64 libraries (glibc 2.41), so the output matches the Pi exactly.

Benefits:

- The PC stays clean: toolchain and arm64 libraries live only in the image (`docker rmi` removes everything).
- Reproducible: any machine with Docker gets the same environment from the Dockerfile.
- No need to copy a sysroot from the Pi; libraries come from the Debian archive.
- Easy upgrade: change `FROM debian:trixie` when the Pi moves to a new Debian release.
- Faster than building on the Pi itself.

Docker is used only to **build**. On the Pi, the binaries run natively against the kernel's `/dev/binder`.

| Option | Pros | Cons |
|---|---|---|
| Build natively on the Pi | Simple, always matches | Slow, development happens on the Pi |
| Ubuntu cross toolchain | Quick to install | glibc mismatch, binaries do not run on the Pi |
| clang + sysroot copied from the Pi | Exact match | Sysroot must be re-synced when the Pi changes |
| **Docker debian:trixie** | Exact match, reproducible, easy to clean | Requires Docker, image is ~777 MB |

## 3. Files in `docker/`

| File | Role |
|---|---|
| `Dockerfile` | Recipe for the `ecall-pi4` image. |
| `toolchain-arm64.cmake` | Tells CMake it is cross-compiling for aarch64. |
| `README.md` | Build commands. |

### 3.1. `Dockerfile` line by line

```dockerfile
FROM debian:trixie
```
Base image: Debian 13 trixie (amd64, runs on the PC). Same Debian release as the Pi, so glibc/libstdc++ match.

```dockerfile
RUN dpkg --add-architecture arm64 && \
```
Enables multiarch: apt can install arm64 packages alongside amd64 ones, so the exact arm64 libraries used on the Pi are available for linking.

```dockerfile
    apt-get update && \
```
Downloads the package lists (amd64 and arm64).

```dockerfile
    apt-get install -y --no-install-recommends \
```
Installs packages. `-y` answers "yes"; `--no-install-recommends` installs only what is required, keeping the image smaller.

| Package | Purpose |
|---|---|
| `crossbuild-essential-arm64` | Cross compiler `aarch64-linux-gnu-gcc/g++` (gcc 14), binutils (`ld`, `readelf`, `objdump`) and `libc6-dev:arm64`. |
| `cmake`, `make` | Project build system. |
| `python3` | Runs `Tools/Commander/src/gen.py` (code generation). |
| `aidl` | Provides `aidl-cpp` to generate C++ from `.aidl` files. |
| `pkg-config` | Library lookup helper. |
| `libasound2-dev:arm64` | ALSA headers + arm64 `libasound.so` (AudioMgrSrv). |
| `libjson-c-dev:arm64` | json-c headers + arm64 `libjson-c.so` (libUtils). |

The `:arm64` suffix installs the arm64 variant. Tools without the suffix (cmake, python3, aidl-cpp) are amd64 and run directly on the PC.

```dockerfile
    rm -rf /var/lib/apt/lists/*
```
Removes the downloaded package lists inside the image to reduce its size. It does not touch the PC.

All steps are chained with `&&` in a single `RUN` so they form one layer and stop on the first error.

```dockerfile
WORKDIR /src
```
Default working directory in the container. The repository is bind-mounted here.

### 3.2. `toolchain-arm64.cmake`

```cmake
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
```
Target is Linux on aarch64. Setting `CMAKE_SYSTEM_NAME` puts CMake in cross-compiling mode.

```cmake
set(CMAKE_C_COMPILER   aarch64-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++)
```
Use the cross compilers instead of the host `gcc`/`g++`.

```cmake
set(CMAKE_FIND_ROOT_PATH /usr/aarch64-linux-gnu)
set(CMAKE_LIBRARY_ARCHITECTURE aarch64-linux-gnu)
list(APPEND CMAKE_LIBRARY_PATH /usr/lib/aarch64-linux-gnu)
list(APPEND CMAKE_PREFIX_PATH /usr/lib/aarch64-linux-gnu /usr)
```
Makes `find_library`/`find_path` look in `/usr/lib/aarch64-linux-gnu`, where multiarch installs `:arm64` packages. For example `find_library(... json-c ...)` in the root `CMakeLists.txt` resolves to `/usr/lib/aarch64-linux-gnu/libjson-c.so`.

```cmake
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY BOTH)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE BOTH)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)
```
- `PROGRAM NEVER`: build-time programs (python3, aidl-cpp) are taken from the build machine.
- `LIBRARY/INCLUDE/PACKAGE BOTH`: search both the root path and normal paths. The image contains only arm64 json-c/asound, so an x86_64 library cannot be linked by mistake.

```cmake
set(CMAKE_BUILD_WITH_INSTALL_RPATH ON)
set(CMAKE_INSTALL_RPATH "\$ORIGIN")
```
Writes `RUNPATH = $ORIGIN` into every binary and `.so`. `$ORIGIN` means "the directory containing this file", so on the Pi the binaries find `libservicebinder.so`, `libUtils.so`, ... in the same directory without `LD_LIBRARY_PATH`. These lines are only in the toolchain file, so native builds are unaffected.

## 4. Docker commands used

| Command | Meaning |
|---|---|
| `docker build -t ecall-pi4 docker/` | Builds the image from `docker/Dockerfile`. `-t` names it; `docker/` is the build context. |
| `docker run ... ecall-pi4 <cmd>` | Creates a container from the image and runs `<cmd>`. |
| `--rm` | Removes the container when the command exits (the image is kept). |
| `-v "$(pwd)":/src` | Bind-mounts the repository at `/src`. Files written there (e.g. `output-arm64/`) appear on the PC. |
| `-w /src` | Working directory for the command. |
| `--user "$(id -u):$(id -g)"` | Runs as your UID/GID instead of root, so generated files are owned by you. |
| `-e IN_CONTAINER=1` | Environment variable that tells `build.sh` it is running inside the container. |
| `-e HOME=/tmp` | With `--user`, your user does not exist in the container and `HOME` would be `/` (not writable). |
| `docker images` | Lists images and their sizes. |
| `docker rmi ecall-pi4` | Removes the image. The next `./build.sh -pi4` rebuilds it. |
| `docker ps -a` | Lists containers (running and stopped). Usually empty thanks to `--rm`. |

Open an interactive shell in the container:

```sh
docker run --rm -it --user "$(id -u):$(id -g)" -v "$(pwd)":/src -w /src ecall-pi4 bash
```

`-it` gives an interactive terminal. Type `exit` to leave (the container is removed because of `--rm`).

## 5. How `./build.sh -pi4` works

1. On the PC, `build.sh` sees `-pi4` and that `IN_CONTAINER` is not set.
2. It runs `docker build -t ecall-pi4 docker/` (cached, so fast).
3. It runs `docker run --rm --user ... -v "$(pwd)":/src -w /src -e IN_CONTAINER=1 -e HOME=/tmp ecall-pi4 ./build.sh <same arguments>` and exits with the container's status.
4. Inside the container, `build.sh` runs again with `IN_CONTAINER=1`:
   - Sets `OUTPUT_DIR=output-arm64/` and `PACKAGE_DIR=output-arm64/package/`, separate from the native `output/`.
   - Skips the host environment check (`ldconfig`, `/lib/modules/$(uname -r)` are meaningless in the container).
   - Generates code (`gen.py`, `aidl-cpp`).
   - Runs `cmake .. -DCMAKE_TOOLCHAIN_FILE=/src/docker/toolchain-arm64.cmake` and `make`.
   - Builds `servicemanager` from `Services/servicemanager/service_manager.c` + `binder.c` with `aarch64-linux-gnu-gcc`.
   - Copies `ECallApp`, `AudioMgrSrv`, `HMIMgrSrv`, `MqttMgrSrv`, `OtaMgrSrv`, `commander`, `servicemanager`, `sample.wav` and all `.so` files into `output-arm64/package/`.

Note: `gen.py` writes absolute paths into `Tools/Commander/src/CMakeLists.txt`. Inside the container these are `/src/...`; the next native build (`./build.sh -debug`) regenerates host paths.

Verify the output on the PC:

```sh
file output-arm64/package/*
docker run --rm -v "$(pwd)/output-arm64/package":/p:ro ecall-pi4 \
    sh -c 'cd /p; for f in *; do echo "== $f"; aarch64-linux-gnu-readelf -d $f | grep -E "NEEDED|RUNPATH"; done'
docker run --rm -v "$(pwd)/output-arm64/package":/p:ro ecall-pi4 \
    sh -c 'cd /p; for f in *; do aarch64-linux-gnu-objdump -T $f; done | grep -o "GLIBC_[0-9.]*" | sort -uV | tail -1'
```

Expected: every file is ELF aarch64, highest required `GLIBC_2.38` (Pi has 2.41), highest `GLIBCXX_3.4.32` (Pi's gcc 14 provides 3.4.33), and `RUNPATH $ORIGIN` on all CMake-built files.

## 6. Deploy and run on the Pi

### 6.1. Runtime libraries (once)

```sh
sudo apt install libasound2 libjson-c5
```

On Debian trixie `libasound2` is provided by `libasound2t64`; both are usually preinstalled.

### 6.2. Copy the package

From the repository root on the PC:

```sh
rsync -avz output-arm64/package/ <user>@<pi-ip>:~/ecall/
```

The trailing `/` copies the directory contents (no extra `package/` folder inside `~/ecall`).

### 6.3. Shared libraries

All files must stay in the same directory (`RUNPATH $ORIGIN`). Check for missing libraries:

```sh
cd ~/ecall
ldd ./ECallApp | grep "not found"
```

No output means everything is found. If the `.so` files are moved elsewhere, use `sudo env LD_LIBRARY_PATH=<dir> ./ECallApp` (plain `sudo` drops `LD_LIBRARY_PATH`).

### 6.4. Binder

The Pi kernel has Binder built in (`CONFIG_ANDROID_BINDER_IPC=y`, binderfs). The repository's kernel drivers under `Services/servicemanager/driver/` are not needed. `/dev/binder` points to `/dev/binderfs/binder` with mode `root 600`, so the programs must run with `sudo`.

libbinder is built with `HAVE_ANDROID_OS=1`; without it `IPCThreadState::talkWithDriver` never issues `BINDER_WRITE_READ` and every service aborts in `joinThreadPool`.

### 6.5. Start order

Run each program in its own terminal:

```sh
cd ~/ecall
sudo ./servicemanager
sudo ./AudioMgrSrv
sudo ./MqttMgrSrv
sudo ./HMIMgrSrv
sudo ./ECallApp
```

1. `servicemanager` first: it is the Binder registry the services register with.
2. `AudioMgrSrv`, `MqttMgrSrv`, `HMIMgrSrv`: register with servicemanager.
3. `ECallApp` last: looks up and calls the services over Binder. If a service is not up yet, it retries with a backoff from 500 ms up to 8 s. `OtaMgrSrv` is started like the other services when the UART is set up (see [Build.md](Build.md) §4).

`HMIMgrSrv` reads stdin, so do not start it in the background with `&`. Type `s` + Enter in the HMIMgrSrv terminal to start an eCall: ECallApp logs `[eCall] IDLE -> PRE_CALL`.

The release build prints no logs; use `./build.sh -pi4 -debug` to get `[INFO]` output.

Quick Binder check:

```sh
sudo ./commander AudioMgrSrv playAudio <file.wav>
```

`Result: OK` means AudioMgrSrv is registered and Binder IPC works.

## 7. Clean up

| Task | Command |
|---|---|
| Remove the Pi build output | `rm -rf output-arm64` |
| Remove the image | `docker rmi ecall-pi4` |
| Remove unused images and build cache | `docker system prune` (asks for confirmation) |
