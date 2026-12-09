# Build, Deploy and Run

Build eCall on an x86_64 Linux PC, copy the package to the Raspberry Pi 4, then run it on the Pi.

> `build.sh` exists only in the repository on the PC. `~/ecall` on the Pi holds binaries only, so you cannot build there.

```
PC (repository)                                  Raspberry Pi 4 (~/ecall)
./build.sh -pi4 -debug  ──►  output-arm64/package/  ──rsync──►  binaries + .so + sample.wav
```

For Docker background, see [Docker.md](Docker.md).

## 1. Build on the PC

Run every command in this section from the repository root.

| Purpose | Command | Output |
|---|---|---|
| Native x86 build (compile check) | `./build.sh -debug` | `output/package/` |
| Native x86 release build | `./build.sh -release` | `output/package/` |
| Raspberry Pi 4 build (Docker) | `./build.sh -pi4 -debug` | `output-arm64/package/` |
| Raspberry Pi 4 release build | `./build.sh -pi4 -release` | `output-arm64/package/` |
| Show all options | `./build.sh -h` | |

Notes:

- The debug build compiles with `-std=c++0x -Werror`, so every warning is reported as an error.
- The first `-pi4` build creates the `ecall-pi4` Docker image, which takes about 1 minute. Later builds reuse it.
- `Tools/Commander/src/gen.py` runs on every build and regenerates the commander plugin table. Its output files are gitignored.

### Clean build

```sh
rm -rf output output-arm64
./build.sh -pi4 -debug
```

### Check the Pi package

```sh
ls output-arm64/package/
file output-arm64/package/ECallApp
```

Expected package contents:

```
ECallApp  AudioMgrSrv  HMIMgrSrv  MqttMgrSrv  OtaMgrSrv  commander  servicemanager
libservicebinder.so  libUtils.so  sample.wav
```

`file` should report `ELF 64-bit LSB ... ARM aarch64`.

## 2. Deploy to the Pi

```sh
rsync -avz --delete output-arm64/package/ <user>@<pi-ip>:~/ecall/
```
```
rsync -avz --delete output-arm64/package/ thanhduoc@192.168.110.253:~/ecall/
```

`--delete` removes old files that are no longer in the package, for example `libAudioSrv.so`, `libHMISrv.so` and `libMqttSrv.so` from the build before the refactor.

## 3. Prepare the Pi (once)

### Binder

`/dev/binder` must exist (it is provided by binderfs in the Raspberry Pi kernel):

```sh
ls -l /dev/binder
```

### UART for the ESP32

Only needed for OtaMgrSrv on real hardware.

1. Add to `/boot/firmware/config.txt`:

   ```
   enable_uart=1
   dtoverlay=disable-bt
   ```

2. Disable the serial console: `sudo raspi-config` → Interface Options → Serial Port → login shell **No**, serial hardware **Yes**.

3. Reboot, then check that the link points to the PL011 UART:

   ```sh
   ls -l /dev/serial0
   ```

   It should point to `ttyAMA0`.

Wiring (both sides are 3.3 V, so no level shifter is needed):

| Pi 4 | | ESP32 |
|---|---|---|
| pin 8, GPIO14 TXD | → | UART2 RX |
| pin 10, GPIO15 RXD | ← | UART2 TX |
| pin 6, GND | — | GND |

## 4. Run on the Pi

Open one terminal per program and run them in this order from `~/ecall`. Binder needs root.

| # | Terminal | Command |
|---|---|---|
| 1 | servicemanager | `sudo ./servicemanager` |
| 2 | HMI | `sudo ./HMIMgrSrv` |
| 3 | Audio | `sudo ./AudioMgrSrv` |
| 4 | MQTT | `sudo ./MqttMgrSrv` |
| 5 | OTA | `sudo ./OtaMgrSrv` (default `/dev/serial0`), or `sudo ./OtaMgrSrv /tmp/ttyPi` for the socat test |
| 6 | App | `sudo ./ECallApp` |

Services can be started after ECallApp. The app retries the connection with a backoff from 500 ms up to 8 s.

To stop a program, press `Ctrl+C` or run `sudo kill <pid>`. Each program exits cleanly on SIGINT and SIGTERM.

Logs go to the terminal and to syslog: `journalctl -f`.

## 5. Test

### eCall flow

Type in the **HMIMgrSrv** terminal, each key followed by Enter:

| Key | Expected in the ECallApp log |
|---|---|
| `s` | IDLE → PRE_CALL, audio prompt starts (311) |
| `c`, within 10 s | PRE_CALL → IDLE, audio stops (511) |
| no key for 10 s | PRE_CALL → SENDING_MSD → CALL_ACTIVE |
| `h` | CALL_ACTIVE → CALLBACK_WAIT. After 60 s with no callback: CALLBACK_WAIT → IDLE |

To simulate a callback while in CALLBACK_WAIT (the app returns to CALL_ACTIVE):

```sh
sudo ./commander MqttMgrSrv inject ecall/callback ok
```

### Commander

General form:

```sh
sudo ./commander <Service> <alias> [args]
sudo ./commander <Service> <id> '<json>'
sudo ./commander <Service> <alias> help
```

Examples:

```sh
sudo ./commander AudioMgrSrv playAudio ./sample.wav     # Result: OK after ~2 s
sudo ./commander AudioMgrSrv stopAudio
sudo ./commander AudioMgrSrv 311 '{"file":"/nope"}'      # Result: IO_ERROR
sudo ./commander MqttMgrSrv publishMsd ecall/msd test
sudo ./commander HMIMgrSrv setLedPattern 1
sudo ./commander OtaMgrSrv otaTrigger 1.2.0 [manifest_url]
sudo ./commander OtaMgrSrv getStatus
sudo ./commander OtaMgrSrv otaConfirm 1.2.0
sudo ./commander OtaMgrSrv otaAbort
sudo ./commander OtaMgrSrv 999 '{}'                       # Result: INVALID_ID
```

Command ids:

- `3xx`: commander waits up to 3 s for the response.
- `5xx`: one-way command, nothing to wait for.
- `7xx`: notifications. Commander prints any it receives as `Notify:`.

### UART without an ESP32 (socat)

`socat` is not part of the project. Install it on the Pi only for this test: `sudo apt install socat`.

Run each block in its own terminal.

1. Create a virtual serial pair:

   ```sh
   socat -d -d pty,raw,echo=0,link=/tmp/ttyPi pty,raw,echo=0,link=/tmp/ttyEsp
   ```

2. Start OtaMgrSrv on one end:

   ```sh
   sudo ./OtaMgrSrv /tmp/ttyPi
   ```

3. Watch the bytes the Pi sends:

   ```sh
   cat /tmp/ttyEsp | xxd -c 16
   ```

4. Trigger an OTA, then answer it as the ESP32 within 500 ms:

   ```sh
   sudo ./commander OtaMgrSrv otaTrigger 1.2.0
   printf '\xAA\x55\xB1\x01\x00\x00\x95\x34' > /tmp/ttyEsp
   ```

Frames to send as the ESP32:

| Frame | Command |
|---|---|
| 0xB1 ACCEPTED | `printf '\xAA\x55\xB1\x01\x00\x00\x95\x34' > /tmp/ttyEsp` |
| 0x71 DOWNLOADING 10% | `printf '\xAA\x55\x71\x09\x00\x01\x0A\x00\x05\x31\x2E\x32\x2E\x30\x71\xCB' > /tmp/ttyEsp` |
| 0x71 TRIAL | `printf '\xAA\x55\x71\x09\x00\x04\x64\x00\x05\x31\x2E\x32\x2E\x30\x14\xAF' > /tmp/ttyEsp` |
| 0x71 CONFIRMED | `printf '\xAA\x55\x71\x09\x00\x05\x64\x00\x05\x31\x2E\x32\x2E\x30\x37\x44' > /tmp/ttyEsp` |
| 0xFF NACK for 0x31 | `printf '\xAA\x55\xFF\x02\x00\x31\x01\x4E\x80' > /tmp/ttyEsp` |

Expected results:

- **No answer to OTA_TRIGGER:** 4 transmissions 500 ms apart, then `Result: TIMEOUT`.
- **ACCEPTED, then the 0x71 frames:** the ECallApp OTA region goes OTA_RUNNING → OTA_TRIAL → OTA_DONE → OTA_IDLE.
- **The Pi never answers a 0x71 frame.**

### Reconnect

Kill a service, for example HMIMgrSrv, while ECallApp is running. ECallApp logs the binder death and retries. Start the service again and ECallApp reconnects by itself.

## 6. Copy logs to the PC

See [toolPi4.md](toolPi4.md).
