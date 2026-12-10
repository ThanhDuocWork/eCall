# Cross-build for Raspberry Pi 4 (Docker)

Builds eCall on an x86_64 PC into aarch64 binaries for a Raspberry Pi 4 running Debian 13 (trixie).

Background and explanations: [DOC/Docker.md](../DOC/Docker.md).
Full build, deploy, run and test steps: [DOC/Build.md](../DOC/Build.md).

## Requirements

- Docker installed, and your user in the `docker` group (`docker run --rm hello-world` works without `sudo`).

## Build

Run from the repository root:

```sh
./build.sh -pi4 -release
./build.sh -pi4 -debug
```

The first run builds the `ecall-pi4` image (about 1 minute). Later runs reuse the cached image.

Output: `output-arm64/package/`

```
ECallApp  AudioMgrSrv  HMIMgrSrv  MqttMgrSrv  OtaMgrSrv  commander  servicemanager
libservicebinder.so  libUtils.so  sample.wav
```

## Rebuild the image manually

```sh
docker build -t ecall-pi4 docker/
```

## Deploy to the Pi

```sh
rsync -avz output-arm64/package/ <user>@<pi-ip>:~/ecall/
```

## Clean

```sh
rm -rf output-arm64
docker rmi ecall-pi4
```
