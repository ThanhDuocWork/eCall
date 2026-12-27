# Raspberry Pi 4 tool commands

Commands for working with eCall on the Pi: SSH setup, copying logs, reading logs, tmux, and stopping programs.

For building and deploying, see [Build.md](Build.md).

## Quick test session

### Start (on the Pi)

```sh
ssh <user>@<pi-ip>
tmux new -s ecall
```

Run each program in its own tmux window. Window 0 already exists; before each of the others, press `Ctrl+b` then `c` to create the next one.

| Window | Command |
|---|---|
| 0 | `cd ~/ecall && sudo ./servicemanager` |
| 1 | `cd ~/ecall && sudo ./HMIMgrSrv` |
| 2 | `cd ~/ecall && sudo ./AudioMgrSrv` |
| 3 | `cd ~/ecall && sudo ./MqttMgrSrv` |
| 4 | `cd ~/ecall && sudo ./OtaMgrSrv`, or `sudo ./OtaMgrSrv /tmp/ttyPi` for the socat test |
| 5 | `cd ~/ecall && sudo ./ECallApp` |

Go to window 1 (`Ctrl+b` then `1`), then type `s`, `c` or `h`, each followed by Enter. The test steps are in [Build.md](Build.md), section 5.

### Copy the logs (on the PC, from the repository root)

```sh
./Tools/pi-logs.sh 15
```

### Stop everything (on the Pi, in a new tmux window)

```sh
sudo pkill -TERM -f 'MgrSrv|ECallApp'
sudo pkill -TERM -x servicemanager
tmux kill-session -t ecall
```

The first command stops the services and the app, the second stops servicemanager, and the third closes the tmux session.

## 1. One-time setup on the PC

```sh
echo 'PI_HOST=<user>@<pi-ip>' > Tools/pi.conf    # gitignored, never committed
ssh-copy-id <user>@<pi-ip>                        # no password prompt on ssh/rsync after this
ssh <user>@<pi-ip>                                # check the connection
```

## 2. One-time setup on the Pi

```sh
sudo usermod -aG adm $USER     # allow reading the system journal; log out and in again afterwards
sudo apt install tmux socat    # tmux for terminals, socat for the UART test
```

## 3. Copy logs to the PC

Run on the PC, from the repository root:

```sh
./Tools/pi-logs.sh        # last 30 minutes
./Tools/pi-logs.sh 5      # last 5 minutes
./Tools/pi-logs.sh 120    # last 2 hours
```

| Output | Content |
|---|---|
| `Logs/pi-<date>_<time>.log` | Logs from all eCall processes in one file, in time order, with the PID of each process |
| `Logs/latest.log` | Always points to the newest file |

The script reads the Pi journal entries tagged `eCall`. Logger writes there in both builds: the debug build also prints to the terminal, the release build writes to syslog only. Keys typed into HMIMgrSrv do not appear as typed, but HMIMgrSrv logs each key as `Key: s`.

`Logs/` is gitignored.

## 4. Read logs directly on the Pi

```sh
journalctl -t eCall -f                       # follow live
journalctl -t eCall --since "10 min ago"     # recent entries
journalctl -t eCall -b                       # since the last boot
journalctl -t eCall -p err                   # errors only
journalctl -t eCall _PID=<pid>               # one process only
journalctl -t eCall -o short-precise         # timestamps with microseconds
```

Get the PID of each program:

```sh
pgrep -a -f 'servicemanager|MgrSrv|ECallApp'
```

## 5. tmux

tmux keeps the programs running after you close SSH, and lets you switch between them from one terminal.

| Action | Command / keys |
|---|---|
| Create a session | `tmux new -s ecall` |
| Reattach after reconnecting SSH | `tmux attach -t ecall` |
| List sessions | `tmux ls` |
| New window | `Ctrl+b` then `c` |
| Go to window N | `Ctrl+b` then `0`…`9` |
| Next / previous window | `Ctrl+b` then `n` / `p` |
| Rename window | `Ctrl+b` then `,` |
| Split the window vertically / horizontally | `Ctrl+b` then `%` / `"` |
| Move between panes | `Ctrl+b` then an arrow key |
| Scroll back | `Ctrl+b` then `[`, arrow keys or PgUp; `q` to leave |
| Detach (programs keep running) | `Ctrl+b` then `d` |
| Close the whole session | `tmux kill-session -t ecall` |

Suggested layout: one window per program, in start order.

| Window | Command |
|---|---|
| 0 | `sudo ./servicemanager` |
| 1 | `sudo ./HMIMgrSrv` (type `s` / `c` / `h` here) |
| 2 | `sudo ./AudioMgrSrv` |
| 3 | `sudo ./MqttMgrSrv` |
| 4 | `sudo ./OtaMgrSrv` |
| 5 | `sudo ./ECallApp` |

## 6. Stop programs

| Method | Signal | Clean shutdown |
|---|---|---|
| `Ctrl+C` in the program's terminal | SIGINT | Yes |
| `sudo kill <pid>` | SIGTERM | Yes |
| `sudo kill -9 <pid>` | SIGKILL | No: killed at once, use only if a program hangs |

Stop everything cleanly:

```sh
sudo pkill -TERM -f 'MgrSrv|ECallApp'
sudo pkill -TERM -x servicemanager
```

Stop the services before servicemanager.

## 7. Typical test round

```sh
# PC: build and deploy
./build.sh -pi4 -debug
rsync -avz --delete output-arm64/package/ <user>@<pi-ip>:~/ecall/

# Pi: run the programs in tmux windows and test (see Build.md, section 5)

# PC: copy the logs
./Tools/pi-logs.sh 15
```

## 8. ESP32 simulator

`Tools/esp32_sim.py` plays the ESP32 side of [OTA_UART_Protocol.md](../platformAI/.ai/Tracking/OTA_UART_Protocol.md) v1.3, so OtaMgrSrv and the app OTA region can be tested without the MCU. It needs only Python 3 (standard library), no socat and no pyserial.

Copy it to the Pi once (on the PC, from the repository root):

```sh
scp Tools/esp32_sim.py <user>@<pi-ip>:~/ecall/
```

Run it in its own tmux window **before** OtaMgrSrv, then start OtaMgrSrv on the link it creates:

| Window | Command |
|---|---|
| 6 | `cd ~/ecall && sudo python3 esp32_sim.py --pty /tmp/ttyPi` |
| 4 | `cd ~/ecall && sudo ./OtaMgrSrv /tmp/ttyPi` |

Run the simulator with `sudo` too. `/tmp` is sticky and world-writable, so with `fs.protected_symlinks=1` (the Debian default) root cannot follow a symlink there that another user owns. Without `sudo`, use a link outside `/tmp`, for example `--pty $HOME/ttyPi`. The link is removed on Ctrl+C or SIGTERM.

Start an OTA from another window: `sudo ./commander OtaMgrSrv otaTrigger A.2`. Other commands: `getStatus`, `otaConfirm A.2`, `otaAbort`.

With a USB-UART adapter wired to the Pi UART instead of a pty: `python3 esp32_sim.py --dev /dev/ttyUSB0` on the machine that holds the adapter, and `sudo ./OtaMgrSrv` on the Pi.

### Options

| Option | Default | Meaning |
|---|---|---|
| `--role anchor\|tag1\|tag2\|tag3` | `anchor` | Role in the status block |
| `--version` | `A.1` | Running version |
| `--scenario LIST` | `normal` | Comma-separated scenarios, see below |
| `--download-s`, `--verify-s` | 10, 1 | DOWNLOADING (0x71 every 10 %) and VERIFYING time |
| `--swap-delay-s` | 0.5 | Time in SWAP_REQUESTED before the reboot. 0x32 is answered in this window |
| `--swap-s`, `--rollback-s` | 5, = swap | Reboot gap: the MCU answers nothing. Real measurement: about 23 s |
| `--trial-timeout-s` | 90 | Trial timer, started once at TRIAL entry, never restarted |
| `--confirm-ready-after-s` | 15 | Tag frame seen after N s of TRIAL (scenario `normal`) |
| `--selftest-fail-s` | 5 | `err=9`: the self-test fails N s into TRIAL |
| `--commit-ms`, `--abort-ms` | 50, 200 | Durable confirm commit time, time to the next chunk boundary on 0x51 |
| `--split-gap-ms`, `--truncate-gap-ms` | 20, 1000 | Gaps for `split-frame` and `truncated-then-valid` |
| `--manifest-dir DIR` | off | Read `DIR/manifest.json` and the image from DIR and check role, version, size, SHA-256, ESP image header and app descriptor for real |
| `--diag` | off | Unsolicited 0xB2 every second, like the firmware DIAG mode |
| `--quiet` | off | Log state transitions and actions only, no frame lines |

Every RX/TX frame is logged in hex with a decoded summary, and every MCU state change, Secondary-slot change and journal write is logged with a timestamp.

### Scenarios

| Scenario | Behaviour |
|---|---|
| `normal` | Tag frame seen 15 s into TRIAL. The first 0x33 (at +10 s) gets SELFTEST_NOT_READY, the retry at +20 s gets CONFIRMED |
| `tag-ready-immediately` | Confirm condition met at TRIAL entry |
| `no-tag` | Never ready: every 0x33 gets SELFTEST_NOT_READY, rollback at 90 s, then 0x71 ROLLED_BACK err 9 |
| `err=N` | Fail with err N in the right phase: 1, 2, 3, 4, 5, 6 in the manifest phase; 7, 10 at 50 % of the download; 8, 13 in VERIFYING (0x71 ERROR, no swap); 11 during the swap (ROLLED_BACK err 11); 9 in TRIAL (ROLLED_BACK err 9). `err=4@verify`, `err=5@verify`, `err=6@verify` move 4, 5, 6 to the image checks |
| `bad-param` | Every 0x31 with a new version gets BAD_PARAM |
| `drop-swap-requested` | The 0x71 SWAP_REQUESTED is not sent (milestone 8). Add `--swap-delay-s 20` so a Pi poll sees SWAP_REQUESTED in 0xB2 |
| `repeat-trial` | 0x71 TRIAL again every 5 s during TRIAL (milestone 9) |
| `never-return` | Silent forever after SWAP_REQUESTED: the Pi ends in OTA_UNKNOWN |
| `lose-b3-once` | The first 0xB3 CONFIRMED is not sent (the commit is done). The Pi retry gets CONFIRMED without a second journal write |
| `bad-crc-once` | The CRC of the first 0xBN reply is corrupted |
| `split-frame` | Every reply and 0x71 is written in two halves, `--split-gap-ms` apart. Above 50 ms the Pi parser closes the first half as a timeout |
| `truncated-then-valid` | On every boot the first 12 bytes of the 0x71 are sent, then the full 0x71 after `--truncate-gap-ms` (BUG-1 case) |

Combine them with commas, for example `--scenario lose-b3-once,tag-ready-immediately`.

### Test images for `--manifest-dir`

```sh
python3 esp32_sim.py --make-fixture /tmp/fx --fixture-kind valid --fixture-version A.2
sudo python3 esp32_sim.py --pty /tmp/ttyPi --manifest-dir /tmp/fx
```

Kinds: `valid`, `bad-sha` (err 8), `not-esp` (err 13), `wrong-role` (err 4, app descriptor), `wrong-version` (err 5, app descriptor), `size-mismatch` (err 6), `too-big` (err 6, manifest phase), `manifest-role` (err 4, manifest phase), `manifest-version` (0xB1 BAD_PARAM). The image check is a simplified ESP32 check (magic `0xE9`, chip id, first segment, `esp_app_desc_t` magic, project `uwb_swap_<role>` and version), not `esp_image_verify()`.

### Self-test

```sh
python3 Tools/esp32_sim.py --selftest
```

It runs offline: the CRC check value, every §9 sample frame encoded byte for byte (and found in the protocol doc when it is next to the script), the frame parser resync cases, and request/reply loops for 0x32, 0x31, 0x33, 0x51, the trial timer and every scenario, on a virtual clock. It ends with `SELFTEST PASS: <n> passed, 0 failed` and exit code 0, or `SELFTEST FAIL` and exit code 1.
