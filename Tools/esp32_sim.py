#!/usr/bin/env python3
"""ESP32 MCU simulator for the eCall OTA UART protocol (platformAI/.ai/Tracking/OTA_UART_Protocol.md v1.3).

Plays the MCU side of the contract so OtaMgrSrv and the ECallApp OTA region can be
tested without the real ESP32. Python 3 standard library only.

Usage:
  python3 Tools/esp32_sim.py --pty /tmp/ttyPi [options]      virtual serial port, then: sudo ./OtaMgrSrv /tmp/ttyPi
  python3 Tools/esp32_sim.py --dev /dev/ttyUSB0 [options]    real serial device, 115200 8N1 raw
  python3 Tools/esp32_sim.py --selftest                      offline checks, exit code 0 on pass
  python3 Tools/esp32_sim.py --make-fixture DIR [--fixture-kind KIND] [--fixture-version A.2]

Main options:
  --role anchor|tag1|tag2|tag3   --version A.1   --scenario LIST (comma separated)
  scenarios: normal, no-tag, tag-ready-immediately, err=N[@manifest|@verify], bad-param,
             drop-swap-requested, repeat-trial, never-return, lose-b3-once, bad-crc-once,
             split-frame, truncated-then-valid
  timings:   --download-s --verify-s --swap-delay-s --swap-s --rollback-s --trial-timeout-s
             --confirm-ready-after-s --selftest-fail-s --commit-ms --abort-ms
             --split-gap-ms --truncate-gap-ms
  --manifest-dir DIR  real manifest/image checks (size, SHA-256, image header, app descriptor)
  --diag              unsolicited 0xB2 every second
  --quiet             log state transitions and actions only, no frame lines
"""

import argparse
import errno
import hashlib
import json
import os
import select
import signal
import stat
import struct
import sys
import tempfile
import termios
import time
import tty

HEADER = b"\xAA\x55"
MAX_PAYLOAD = 512
INTER_BYTE_TIMEOUT_S = 0.05

CMD_OTA_TRIGGER = 0x31
CMD_GET_STATUS = 0x32
CMD_OTA_CONFIRM = 0x33
CMD_OTA_ABORT = 0x51
CMD_MCU_STATUS = 0x71
CMD_NACK = 0xFF
RESPONSE_FLAG = 0x80

NACK_BAD_PAYLOAD = 0x01
NACK_UNKNOWN_CMD = 0x02
NACK_BAD_CRC = 0x03

TRIGGER_ACCEPTED = 0
TRIGGER_BUSY = 1
TRIGGER_SAME_VERSION = 2
TRIGGER_BAD_PARAM = 3

CONFIRM_CONFIRMED = 0
CONFIRM_NOT_IN_TRIAL = 1
CONFIRM_VERSION_MISMATCH = 2
CONFIRM_SELFTEST_NOT_READY = 3

IDLE = 0
DOWNLOADING = 1
VERIFYING = 2
SWAP_REQUESTED = 3
TRIAL = 4
CONFIRMED = 5
ROLLED_BACK = 6
ERROR = 0xFF

ERR_NONE = 0
ERR_WIFI = 1
ERR_HTTP_MANIFEST = 2
ERR_MANIFEST_PARSE = 3
ERR_ROLE_MISMATCH = 4
ERR_VERSION_MISMATCH = 5
ERR_SIZE = 6
ERR_HTTP_IMAGE = 7
ERR_SHA_MISMATCH = 8
ERR_SELFTEST_FAIL = 9
ERR_FLASH_WRITE = 10
ERR_SWAP = 11
ERR_ABORTED = 12
ERR_IMAGE_INVALID = 13

STATE_NAMES = {
    IDLE: "IDLE", DOWNLOADING: "DOWNLOADING", VERIFYING: "VERIFYING", SWAP_REQUESTED: "SWAP_REQUESTED",
    TRIAL: "TRIAL", CONFIRMED: "CONFIRMED", ROLLED_BACK: "ROLLED_BACK", ERROR: "ERROR",
}
ERR_NAMES = {
    0: "NONE", 1: "WIFI", 2: "HTTP_MANIFEST", 3: "MANIFEST_PARSE", 4: "ROLE_MISMATCH", 5: "VERSION_MISMATCH",
    6: "SIZE", 7: "HTTP_IMAGE", 8: "SHA_MISMATCH", 9: "SELFTEST_FAIL", 10: "FLASH_WRITE", 11: "SWAP",
    12: "ABORTED", 13: "IMAGE_INVALID",
}
TRIGGER_NAMES = {0: "ACCEPTED", 1: "BUSY", 2: "SAME_VERSION", 3: "BAD_PARAM"}
CONFIRM_NAMES = {0: "CONFIRMED", 1: "NOT_IN_TRIAL", 2: "VERSION_MISMATCH", 3: "SELFTEST_NOT_READY"}
NACK_NAMES = {1: "BAD_PAYLOAD", 2: "UNKNOWN_CMD", 3: "BAD_CRC"}
CMD_NAMES = {
    0x31: "OTA_TRIGGER", 0x32: "GET_STATUS", 0x33: "OTA_CONFIRM", 0x51: "OTA_ABORT", 0x71: "MCU_STATUS",
    0xB1: "OTA_TRIGGER_RSP", 0xB2: "GET_STATUS_RSP", 0xB3: "OTA_CONFIRM_RSP", 0xFF: "NACK",
}
ROLES = ("anchor", "tag1", "tag2", "tag3")
SESSION_STATES = (DOWNLOADING, VERIFYING, SWAP_REQUESTED, TRIAL)
PRE_SWAP_ERRS = (1, 2, 3, 4, 5, 6, 7, 8, 10, 13)
ERR_DEFAULT_PHASE = {
    1: "manifest", 2: "manifest", 3: "manifest", 4: "manifest", 5: "manifest", 6: "manifest",
    7: "download", 10: "download", 8: "verify", 13: "verify", 11: "swap", 9: "trial",
}
DEFAULT_URL = "http://192.168.1.10:8000/manifest.json"
DEFAULT_SLOT_SIZE = 0x180000
ESP_IMAGE_MAGIC = 0xE9
ESP_APP_DESC_MAGIC = 0xABCD5432
ESP_CHIP_ID_ESP32 = 0
APP_DESC_OFFSET = 32
APP_DESC_SIZE = 256


def crc16_ccitt_false(data, crc=0xFFFF):
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def encode_frame(cmd, payload=b""):
    payload = bytes(payload)
    if len(payload) > MAX_PAYLOAD:
        raise ValueError("payload above %d bytes" % MAX_PAYLOAD)
    body = bytes([cmd, len(payload) & 0xFF, (len(payload) >> 8) & 0xFF]) + payload
    crc = crc16_ccitt_false(body)
    return HEADER + body + bytes([crc & 0xFF, (crc >> 8) & 0xFF])


def lp(data):
    data = bytes(data)
    if len(data) > 255:
        raise ValueError("string above 255 bytes")
    return bytes([len(data)]) + data


def parse_lp_strings(payload, count):
    out = []
    pos = 0
    for _ in range(count):
        if pos >= len(payload):
            return None
        n = payload[pos]
        pos += 1
        if pos + n > len(payload):
            return None
        out.append(bytes(payload[pos:pos + n]))
        pos += n
    if pos != len(payload):
        return None
    return out


def build_status(state, progress, err, version, role):
    return bytes([state, progress, err]) + lp(version) + lp(role)


def parse_status(payload):
    if len(payload) < 4:
        return None
    ver_end = 4 + payload[3]
    if len(payload) < ver_end:
        return None
    role = b""
    if len(payload) > ver_end:
        role_len = payload[ver_end]
        if len(payload) >= ver_end + 1 + role_len:
            role = bytes(payload[ver_end + 1:ver_end + 1 + role_len])
    return {"state": payload[0], "progress": payload[1], "err": payload[2],
            "version": bytes(payload[4:ver_end]), "role": role}


def text(data):
    return "".join(chr(c) if 0x20 <= c <= 0x7E else "?" for c in data)


def hexs(data):
    return " ".join("%02X" % b for b in data)


def state_name(state):
    return STATE_NAMES.get(state, "UNKNOWN")


def format_status(status):
    return "state=%s(%d) progress=%d%% err=%s(%d) version=%s role=%s" % (
        state_name(status["state"]), status["state"], status["progress"],
        ERR_NAMES.get(status["err"], "UNKNOWN"), status["err"],
        text(status["version"]) or "<empty>", text(status["role"]) or "<none>")


def describe(cmd, payload):
    name = CMD_NAMES.get(cmd, "CMD_0x%02X" % cmd)
    if cmd == CMD_OTA_TRIGGER:
        parts = parse_lp_strings(payload, 2)
        if parts is None:
            return name + " <malformed>"
        return "%s version=%s url=%s" % (name, text(parts[0]), text(parts[1]) or "<default>")
    if cmd == CMD_OTA_CONFIRM:
        parts = parse_lp_strings(payload, 1)
        return name + (" <malformed>" if parts is None else " version=" + text(parts[0]))
    if cmd in (CMD_MCU_STATUS, CMD_GET_STATUS | RESPONSE_FLAG):
        status = parse_status(payload)
        return name + (" <malformed>" if status is None else " " + format_status(status))
    if cmd == CMD_OTA_TRIGGER | RESPONSE_FLAG and len(payload) == 1:
        return "%s %s" % (name, TRIGGER_NAMES.get(payload[0], "UNKNOWN(%d)" % payload[0]))
    if cmd == CMD_OTA_CONFIRM | RESPONSE_FLAG and len(payload) == 1:
        return "%s %s" % (name, CONFIRM_NAMES.get(payload[0], "UNKNOWN(%d)" % payload[0]))
    if cmd == CMD_NACK and len(payload) == 2:
        return "%s cmd=0x%02X reason=%s" % (name, payload[0], NACK_NAMES.get(payload[1], "0x%02X" % payload[1]))
    return name + ("" if not payload else " payload=" + hexs(payload))


class FrameParser:
    def __init__(self):
        self.buf = bytearray()
        self.last_rx = None

    def reset(self):
        self.buf = bytearray()
        self.last_rx = None

    def push(self, data, now):
        events = []
        if self.buf and self.last_rx is not None and now - self.last_rx > INTER_BYTE_TIMEOUT_S:
            if len(self.buf) >= 3 and self.buf[:2] == HEADER:
                events.append(("timeout", self.buf[2], b"", bytes(self.buf)))
                del self.buf[:2]
            self._scan(events)
            self.buf = bytearray()
        self.buf.extend(data)
        self.last_rx = now
        self._scan(events)
        return events

    def _scan(self, events):
        while True:
            idx = self.buf.find(HEADER)
            if idx < 0:
                keep = self.buf[-1:] == b"\xAA"
                self.buf = bytearray(b"\xAA") if keep else bytearray()
                return
            del self.buf[:idx]
            if len(self.buf) < 5:
                return
            cmd = self.buf[2]
            length = self.buf[3] | (self.buf[4] << 8)
            if length > MAX_PAYLOAD:
                events.append(("len_error", cmd, b"", bytes(self.buf[:5])))
                del self.buf[:2]
                continue
            total = 7 + length
            if len(self.buf) < total:
                return
            rx_crc = self.buf[5 + length] | (self.buf[6 + length] << 8)
            if crc16_ccitt_false(self.buf[2:5 + length]) != rx_crc:
                events.append(("crc_error", cmd, b"", bytes(self.buf[:total])))
                del self.buf[:2]
                continue
            events.append(("frame", cmd, bytes(self.buf[5:5 + length]), bytes(self.buf[:total])))
            del self.buf[:total]


def split_frames(data):
    parser = FrameParser()
    return [(cmd, payload) for kind, cmd, payload, _ in parser.push(data, 0.0) if kind == "frame"]


class Clock:
    def now(self):
        return time.monotonic()

    def sleep(self, seconds):
        if seconds > 0:
            time.sleep(seconds)


class FakeClock:
    def __init__(self):
        self.t = 0.0

    def now(self):
        return self.t

    def sleep(self, seconds):
        if seconds > 0:
            self.t += seconds


class Scheduler:
    def __init__(self, clock):
        self.clock = clock
        self.events = []
        self.seq = 0

    def call_later(self, delay, fn, tag=None):
        self.seq += 1
        event = {"due": self.clock.now() + max(0.0, delay), "seq": self.seq, "fn": fn, "tag": tag, "cancelled": False}
        self.events.append(event)
        return event

    def cancel(self, *tags):
        for event in self.events:
            if event["tag"] in tags:
                event["cancelled"] = True
        self.events = [e for e in self.events if not e["cancelled"]]

    def pending(self, tag):
        return any(e["tag"] == tag and not e["cancelled"] for e in self.events)

    def next_due(self):
        live = [e for e in self.events if not e["cancelled"]]
        return min(e["due"] for e in live) if live else None

    def run_due(self):
        while True:
            live = [e for e in self.events if not e["cancelled"] and e["due"] <= self.clock.now()]
            if not live:
                return
            event = min(live, key=lambda e: (e["due"], e["seq"]))
            self.events.remove(event)
            event["fn"]()

    def advance(self, seconds):
        target = self.clock.now() + seconds
        while True:
            due = self.next_due()
            if due is None or due > target:
                break
            if due > self.clock.now():
                self.clock.t = due
            self.run_due()
        self.clock.t = target


class Logger:
    def __init__(self, clock, quiet=False, sink=None):
        self.clock = clock
        self.quiet = quiet
        self.sink = sink
        self.t0 = clock.now()

    def _emit(self, line):
        stamp = "%s +%8.3fs" % (time.strftime("%H:%M:%S"), self.clock.now() - self.t0)
        out = "[%s] %s" % (stamp, line)
        if self.sink is not None:
            self.sink.append(out)
        else:
            print(out, flush=True)

    def frame(self, direction, raw, cmd, payload, note=""):
        if self.quiet:
            return
        self._emit("%s %s | %s%s" % (direction, hexs(raw), describe(cmd, payload), note))

    def event(self, msg):
        self._emit(msg)


class Scenario:
    READINESS = ("normal", "no-tag", "tag-ready-immediately")
    FLAGS = ("bad-param", "drop-swap-requested", "repeat-trial", "never-return", "lose-b3-once",
             "bad-crc-once", "split-frame", "truncated-then-valid")

    def __init__(self, spec):
        self.spec = spec
        self.readiness = "normal"
        self.err = None
        self.err_phase = None
        self.flags = set()
        readiness_given = False
        for item in [s.strip() for s in spec.split(",") if s.strip()]:
            if item in self.READINESS:
                if readiness_given:
                    raise ValueError("only one of %s may be given" % ", ".join(self.READINESS))
                readiness_given = True
                self.readiness = item
            elif item in self.FLAGS:
                self.flags.add(item)
            elif item.startswith("err="):
                if self.err is not None:
                    raise ValueError("only one err=N may be given")
                self._parse_err(item[4:])
            else:
                raise ValueError("unknown scenario '%s'" % item)

    def _parse_err(self, value):
        code, _, phase = value.partition("@")
        try:
            err = int(code)
        except ValueError:
            raise ValueError("err=N needs a number, got '%s'" % code)
        if err not in ERR_DEFAULT_PHASE:
            raise ValueError("err=%d is not injectable (use 1-11 or 13; 12 comes from 0x51)" % err)
        if phase:
            if err not in (4, 5, 6) or phase not in ("manifest", "verify"):
                raise ValueError("phase override is only allowed as err=4|5|6@manifest|@verify")
        self.err = err
        self.err_phase = phase or ERR_DEFAULT_PHASE[err]

    def has(self, flag):
        return flag in self.flags


def make_esp_image(version, project, size, chip_id=ESP_CHIP_ID_ESP32):
    header = struct.pack("<BBBBI", ESP_IMAGE_MAGIC, 1, 2, 0x20, 0x400D0018)
    header += struct.pack("<B3sHBHHI B", 0xEE, b"\x00\x00\x00", chip_id, 0, 0, 0xFFFF, 0, 0)
    header = header[:24].ljust(24, b"\x00")
    desc = struct.pack("<III I", ESP_APP_DESC_MAGIC, 0, 0, 0)
    desc += version.encode()[:31].ljust(32, b"\x00")
    desc += project.encode()[:31].ljust(32, b"\x00")
    desc += b"00:00:00".ljust(16, b"\x00") + b"Jan  1 2026".ljust(16, b"\x00")
    desc += b"v5.x-sim".ljust(32, b"\x00") + b"\x00" * 32
    desc = desc.ljust(APP_DESC_SIZE, b"\x00")
    segment = struct.pack("<II", 0x3F400020, APP_DESC_SIZE) + desc
    image = header + segment
    if size < len(image):
        raise ValueError("image size below %d bytes" % len(image))
    return image + b"\xFF" * (size - len(image))


def check_esp_image(data, expected_project, target_version):
    if len(data) < APP_DESC_OFFSET + APP_DESC_SIZE or data[0] != ESP_IMAGE_MAGIC or data[1] == 0:
        return ERR_IMAGE_INVALID, "not an ESP application image (magic/segment count)"
    chip_id = data[12] | (data[13] << 8)
    if chip_id != ESP_CHIP_ID_ESP32:
        return ERR_IMAGE_INVALID, "wrong chip id %d" % chip_id
    seg_len = struct.unpack_from("<I", data, 28)[0]
    if seg_len < APP_DESC_SIZE or 32 + seg_len > len(data):
        return ERR_IMAGE_INVALID, "bad first segment length %d" % seg_len
    if struct.unpack_from("<I", data, APP_DESC_OFFSET)[0] != ESP_APP_DESC_MAGIC:
        return ERR_IMAGE_INVALID, "no esp_app_desc_t in the first segment"
    version = data[APP_DESC_OFFSET + 16:APP_DESC_OFFSET + 48].split(b"\x00")[0]
    project = data[APP_DESC_OFFSET + 48:APP_DESC_OFFSET + 80].split(b"\x00")[0]
    if project != expected_project.encode():
        return ERR_ROLE_MISMATCH, "app descriptor project '%s', expected '%s'" % (text(project), expected_project)
    if version != target_version:
        return ERR_VERSION_MISMATCH, "app descriptor version '%s', target '%s'" % (text(version), text(target_version))
    return ERR_NONE, "image valid, project '%s' version '%s'" % (text(project), text(version))


FIXTURE_KINDS = ("valid", "bad-sha", "not-esp", "wrong-role", "wrong-version", "size-mismatch", "too-big",
                 "manifest-role", "manifest-version")


def make_fixture(directory, kind, role, version, size, slot_size):
    os.makedirs(directory, exist_ok=True)
    project = "uwb_swap_" + role
    other_role = "tag1" if role == "anchor" else "anchor"
    if kind == "not-esp":
        image = hashlib.sha256(b"not an esp image").digest() * (size // 32 + 1)
        image = image[:size]
    elif kind == "wrong-role":
        image = make_esp_image(version, "uwb_swap_" + other_role, size)
    elif kind == "wrong-version":
        image = make_esp_image(version + "-x", project, size)
    else:
        image = make_esp_image(version, project, size)
    name = "%s-%s.bin" % (role, version)
    with open(os.path.join(directory, name), "wb") as f:
        f.write(image)
    manifest = {
        "project": "UWB-DW3000",
        "role": other_role if kind == "manifest-role" else role,
        "version": version + "-x" if kind == "manifest-version" else version,
        "image_url": "http://192.168.1.10:8000/fw/" + name,
        "size": len(image) + 1 if kind == "size-mismatch" else (slot_size + 1 if kind == "too-big" else len(image)),
        "sha256": hashlib.sha256(image if kind != "bad-sha" else image + b"x").hexdigest(),
    }
    with open(os.path.join(directory, "manifest.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")
    return manifest


class McuSim:
    def __init__(self, cfg, scenario, write, clock, scheduler, log):
        self.cfg = cfg
        self.sc = scenario
        self.write = write
        self.clock = clock
        self.sched = scheduler
        self.log = log
        self.parser = FrameParser()
        self.role = cfg.role.encode()
        self.running_version = cfg.version.encode()
        self.default_url = cfg.default_url.encode()
        self.project = cfg.project_name or "uwb_swap_" + cfg.role
        self.state = IDLE
        self.progress = 0
        self.err = ERR_NONE
        self.session = None
        self.session_count = 0
        self.rescue_version = None
        self.committed_version = None
        self.journal_writes = 0
        self.tag_seen = False
        self.trial_started = None
        self.offline = False
        self.dead = False
        self.secondary = "empty"
        self.manifest = None
        self.b3_dropped = False
        self.crc_corrupted = False
        self.replies = 0

    def start(self):
        self.log.event("MCU boot: role=%s version=%s scenario=%s" % (
            text(self.role), text(self.running_version), self.sc.spec))
        self._boot_notify()
        if self.cfg.diag:
            self.sched.call_later(1.0, self._diag_tick, tag="diag")

    def status_payload(self):
        return build_status(self.state, self.progress, self.err, self.running_version, self.role)

    def _set_state(self, state, progress=None, err=None, reason=""):
        old = (self.state, self.progress, self.err)
        self.state = state
        if progress is not None:
            self.progress = progress
        if err is not None:
            self.err = err
        if old[0] != state or old[2] != self.err:
            self.log.event("STATE %s -> %s progress=%d%% err=%s(%d) version=%s%s" % (
                state_name(old[0]), state_name(state), self.progress, ERR_NAMES.get(self.err, "?"), self.err,
                text(self.running_version), (" (" + reason + ")") if reason else ""))

    def _set_secondary(self, content, action):
        self.log.event("SECONDARY %s: %s -> %s" % (action, self.secondary, content))
        self.secondary = content

    def _send(self, cmd, payload, kind):
        if self.offline:
            self.log.event("TX %s suppressed (MCU offline)" % CMD_NAMES.get(cmd, hex(cmd)))
            return
        raw = encode_frame(cmd, payload)
        note = ""
        if kind == "reply":
            self.replies += 1
            if (cmd == CMD_OTA_CONFIRM | RESPONSE_FLAG and payload == bytes([CONFIRM_CONFIRMED])
                    and self.sc.has("lose-b3-once") and not self.b3_dropped):
                self.b3_dropped = True
                self.log.frame("TX-DROPPED", raw, cmd, payload, "  [scenario lose-b3-once: not written]")
                return
            if self.sc.has("bad-crc-once") and not self.crc_corrupted:
                self.crc_corrupted = True
                raw = raw[:-2] + bytes([raw[-2] ^ 0xFF, raw[-1]])
                note = "  [scenario bad-crc-once: CRC corrupted]"
        if kind == "diag":
            note = "  [DIAG]"
        self.log.frame("TX", raw, cmd, payload, note)
        if self.sc.has("split-frame") and kind in ("reply", "notify"):
            half = len(raw) // 2
            self.write(raw[:half])
            self.clock.sleep(self.cfg.split_gap_ms / 1000.0)
            self.write(raw[half:])
        else:
            self.write(raw)

    def _reply(self, cmd, payload):
        self._send(cmd | RESPONSE_FLAG, payload, "reply")

    def _nack(self, cmd, reason):
        self._send(CMD_NACK, bytes([cmd, reason]), "nack")

    def _notify(self):
        self._send(CMD_MCU_STATUS, self.status_payload(), "notify")

    def _boot_notify(self):
        if self.sc.has("truncated-then-valid") and not self.offline:
            raw = encode_frame(CMD_MCU_STATUS, self.status_payload())[:12]
            self.log.frame("TX-TRUNC", raw, CMD_MCU_STATUS, b"", "  [scenario truncated-then-valid: first 12 bytes only]")
            self.write(raw)
            self.sched.call_later(self.cfg.truncate_gap_ms / 1000.0, self._notify, tag="boot")
            return
        self._notify()

    def _diag_tick(self):
        if not self.offline:
            self._send(CMD_GET_STATUS | RESPONSE_FLAG, self.status_payload(), "diag")
        self.sched.call_later(1.0, self._diag_tick, tag="diag")

    def on_rx(self, data):
        if not data:
            return
        if self.offline:
            self.log.event("RX %d bytes dropped (MCU %s): %s" % (
                len(data), "silent" if self.dead else "rebooting", hexs(data)))
            return
        for kind, cmd, payload, raw in self.parser.push(data, self.clock.now()):
            if kind == "frame":
                self.log.frame("RX", raw, cmd, payload)
                self.on_frame(cmd, payload)
            elif kind == "crc_error":
                self.log.event("RX bad CRC, frame dropped: %s" % hexs(raw))
                if cmd != CMD_NACK:
                    self._nack(cmd, NACK_BAD_CRC)
            elif kind == "len_error":
                self.log.event("RX LEN > %d, frame dropped: %s" % (MAX_PAYLOAD, hexs(raw)))
            else:
                self.log.event("RX truncated frame dropped after %d ms idle: %s" % (
                    int(INTER_BYTE_TIMEOUT_S * 1000), hexs(raw)))

    def on_frame(self, cmd, payload):
        if cmd == CMD_GET_STATUS:
            if payload:
                self._nack(cmd, NACK_BAD_PAYLOAD)
                return
            self._reply(cmd, self.status_payload())
        elif cmd == CMD_OTA_TRIGGER:
            self._on_trigger(payload)
        elif cmd == CMD_OTA_CONFIRM:
            self._on_confirm(payload)
        elif cmd == CMD_OTA_ABORT:
            if payload:
                self._nack(cmd, NACK_BAD_PAYLOAD)
                return
            self._on_abort()
        elif cmd == CMD_NACK:
            self.log.event("NACK from the Pi ignored (no answer to a NACK)")
        else:
            self._nack(cmd, NACK_UNKNOWN_CMD)

    def _load_manifest(self):
        path = os.path.join(self.cfg.manifest_dir, "manifest.json")
        try:
            with open(path, "rb") as f:
                raw = f.read()
        except OSError as exc:
            return None, ERR_HTTP_MANIFEST, "manifest not readable: %s" % exc
        try:
            manifest = json.loads(raw.decode("utf-8"))
            if not isinstance(manifest, dict):
                raise ValueError("not a JSON object")
            for key, kind in (("role", str), ("version", str), ("image_url", str), ("size", int), ("sha256", str)):
                if not isinstance(manifest.get(key), kind):
                    raise ValueError("missing or wrong type: " + key)
        except ValueError as exc:
            return None, ERR_MANIFEST_PARSE, "manifest parse error: %s" % exc
        return manifest, ERR_NONE, "manifest %s" % path

    def _on_trigger(self, payload):
        parts = parse_lp_strings(payload, 2)
        if parts is None:
            self._nack(CMD_OTA_TRIGGER, NACK_BAD_PAYLOAD)
            return
        version, url = parts
        effective_url = url or self.default_url
        if not version:
            self._reply(CMD_OTA_TRIGGER, bytes([TRIGGER_BAD_PARAM]))
            return
        if self.state in SESSION_STATES:
            s = self.session
            if version == s["target"] and effective_url == s["url"] and not s["abort"]:
                self.log.event("OTA_TRIGGER retry of session %d, no new download" % s["id"])
                self._reply(CMD_OTA_TRIGGER, bytes([TRIGGER_ACCEPTED]))
            else:
                self.log.event("OTA_TRIGGER refused: session %d (%s) in progress%s" % (
                    s["id"], text(s["target"]), ", abort pending" if s["abort"] else ""))
                self._reply(CMD_OTA_TRIGGER, bytes([TRIGGER_BUSY]))
            return
        if version == self.running_version:
            self._reply(CMD_OTA_TRIGGER, bytes([TRIGGER_SAME_VERSION]))
            return
        if self.sc.has("bad-param"):
            self._reply(CMD_OTA_TRIGGER, bytes([TRIGGER_BAD_PARAM]))
            return
        if self.cfg.manifest_dir:
            manifest, err, _ = self._load_manifest()
            if manifest is not None and manifest["version"].encode() != version:
                self.log.event("manifest version %s != target %s: BAD_PARAM before answering" % (
                    manifest["version"], text(version)))
                self._reply(CMD_OTA_TRIGGER, bytes([TRIGGER_BAD_PARAM]))
                return
        self._reply(CMD_OTA_TRIGGER, bytes([TRIGGER_ACCEPTED]))
        self._start_session(version, effective_url)

    def _start_session(self, version, url):
        self.sched.cancel("session", "trial", "boot")
        self.session_count += 1
        self.session = {"id": self.session_count, "target": version, "url": url, "abort": False}
        self.committed_version = None
        self.manifest = None
        self.log.event("SESSION %d start: target=%s url=%s" % (self.session_count, text(version), text(url)))
        self._set_secondary("erased", "new download")
        self._set_state(DOWNLOADING, 0, ERR_NONE, "OTA_TRIGGER accepted")
        self._notify()
        self.sched.call_later(min(0.5, self.cfg.download_s / 10.0), self._manifest_phase, tag="session")

    def _injected(self, phase):
        return self.sc.err if self.sc.err is not None and self.sc.err_phase == phase else None

    def _manifest_phase(self):
        if self.session["abort"]:
            return
        err = self._injected("manifest")
        if err is not None:
            self._fail(err, "scenario err=%d in the manifest phase" % err)
            return
        if self.cfg.manifest_dir:
            manifest, err, info = self._load_manifest()
            if manifest is None:
                self._fail(err, info)
                return
            self.log.event("Manifest loaded: %s" % json.dumps(manifest))
            if manifest["role"].encode() != self.role:
                self._fail(ERR_ROLE_MISMATCH, "manifest role %s" % manifest["role"])
                return
            if manifest["version"].encode() != self.session["target"]:
                self._fail(ERR_VERSION_MISMATCH, "manifest version %s" % manifest["version"])
                return
            if manifest["size"] <= 0 or manifest["size"] > self.cfg.slot_size:
                self._fail(ERR_SIZE, "manifest size %d, slot %d" % (manifest["size"], self.cfg.slot_size))
                return
            self.manifest = manifest
        self._set_secondary("B (partial)", "download writes")
        self.sched.call_later(self.cfg.download_s / 10.0, lambda: self._download_tick(1), tag="session")

    def _download_tick(self, step):
        if self.session["abort"]:
            return
        if step == 5:
            err = self._injected("download")
            if err is not None:
                self._fail(err, "scenario err=%d during the download" % err)
                return
        if step < 10:
            self.progress = step * 10
            self.log.event("DOWNLOADING %d%%" % self.progress)
            self._notify()
            self.sched.call_later(self.cfg.download_s / 10.0, lambda: self._download_tick(step + 1), tag="session")
            return
        self._set_secondary("B (complete, unverified)", "download done")
        self._set_state(VERIFYING, 100, ERR_NONE, "download complete")
        self._notify()
        self.sched.call_later(self.cfg.verify_s, self._verify_done, tag="session")

    def _verify_done(self):
        if self.session["abort"]:
            return
        err = self._injected("verify")
        if err is not None:
            self._fail(err, "scenario err=%d in VERIFYING" % err)
            return
        if self.manifest is not None:
            err, info = self._verify_image()
            self.log.event("Image check: %s" % info)
            if err != ERR_NONE:
                self._fail(err, info)
                return
        self._request_swap()

    def _verify_image(self):
        name = os.path.basename(self.manifest["image_url"].split("?")[0])
        path = os.path.join(self.cfg.manifest_dir, name)
        try:
            with open(path, "rb") as f:
                data = f.read()
        except OSError as exc:
            return ERR_HTTP_IMAGE, "image %s not readable: %s" % (path, exc)
        if len(data) != self.manifest["size"] or len(data) > self.cfg.slot_size:
            return ERR_SIZE, "received %d bytes, manifest size %d, slot %d" % (
                len(data), self.manifest["size"], self.cfg.slot_size)
        digest = hashlib.sha256(data).hexdigest()
        if digest != self.manifest["sha256"].lower():
            return ERR_SHA_MISMATCH, "sha256 %s != manifest %s" % (digest, self.manifest["sha256"])
        return check_esp_image(data, self.project, self.session["target"])

    def _fail(self, err, reason):
        self.sched.cancel("session")
        self.log.event("Pre-swap failure err %d %s: %s; download task stopped" % (err, ERR_NAMES[err], reason))
        self._set_secondary("invalid", "invalidate after error")
        self._set_state(ERROR, 0, err, reason)
        self._notify()

    def _request_swap(self):
        self.log.event("JOURNAL swap request recorded (swap commit point, session %d)" % self.session["id"])
        self._set_state(SWAP_REQUESTED, 100, ERR_NONE, "image verified")
        if self.sc.has("drop-swap-requested"):
            self.log.event("0x71 SWAP_REQUESTED suppressed (scenario drop-swap-requested)")
        else:
            self._notify()
        self.sched.call_later(self.cfg.swap_delay_s, self._reboot_for_swap, tag="session")

    def _go_offline(self, reason):
        self.offline = True
        self.parser.reset()
        self.sched.cancel("boot")
        self.log.event("MCU OFFLINE: %s" % reason)

    def _come_online(self, reason):
        self.offline = False
        self.parser.reset()
        self.log.event("MCU ONLINE: %s" % reason)

    def _reboot_for_swap(self):
        if self.sc.has("never-return"):
            self.dead = True
            self._go_offline("reboot for swap, scenario never-return: the MCU stays silent")
            return
        self._go_offline("reboot, bootloader swaps A<->B (%.1f s)" % self.cfg.swap_s)
        self.sched.call_later(self.cfg.swap_s, self._swap_finished, tag="session")

    def _swap_finished(self):
        if self._injected("swap") is not None:
            self._come_online("boot A after journal reverse (scenario err=11)")
            self._set_secondary("B (rejected)", "journal reverse")
            self._set_state(ROLLED_BACK, 0, ERR_SWAP, "swap failed, journal reversed to A")
            self._boot_notify()
            return
        self.rescue_version = self.running_version
        self.running_version = self.session["target"]
        self._set_secondary("A %s (rescue image, read-only)" % text(self.rescue_version), "swap done")
        self._come_online("boot B %s in TRIAL" % text(self.running_version))
        self.tag_seen = False
        self.trial_started = self.clock.now()
        self._set_state(TRIAL, 100, ERR_NONE, "trial boot, trial timer %.0f s started" % self.cfg.trial_timeout_s)
        self.sched.call_later(self.cfg.trial_timeout_s, self._trial_timer_expired, tag="trial")
        if self.sc.readiness == "tag-ready-immediately":
            self._tag_frame_seen()
        elif self.sc.readiness == "normal":
            self.sched.call_later(self.cfg.confirm_ready_after_s, self._tag_frame_seen, tag="trial")
        else:
            self.log.event("Scenario no-tag: no Tag frame will be seen in this trial boot")
        if self._injected("trial") is not None:
            self.sched.call_later(self.cfg.selftest_fail_s, self._selftest_failed, tag="trial")
        if self.sc.has("repeat-trial"):
            self.sched.call_later(5.0, self._repeat_trial, tag="trial")
        self._boot_notify()

    def _tag_frame_seen(self):
        if self.state == TRIAL and not self.tag_seen:
            self.tag_seen = True
            self.log.event("Tag frame seen at +%.1f s of the trial: confirm condition met (waiting for 0x33)" % (
                self.clock.now() - self.trial_started))

    def _repeat_trial(self):
        if self.state == TRIAL:
            self.log.event("Scenario repeat-trial: TRIAL reported again")
            self._notify()
            self.sched.call_later(5.0, self._repeat_trial, tag="trial")

    def _selftest_failed(self):
        self._rollback(ERR_SELFTEST_FAIL, "local self-test failed (scenario err=9)")

    def _trial_timer_expired(self):
        self._rollback(ERR_SELFTEST_FAIL, "trial timer %.0f s expired without a confirm" % self.cfg.trial_timeout_s)

    def _rollback(self, err, reason):
        self.sched.cancel("trial")
        self.log.event("ROLLBACK: %s; reboot, bootloader restores A" % reason)
        self._go_offline("reboot, rollback B->A (%.1f s)" % self.cfg.rollback_s)

        def done():
            rejected = self.running_version
            self.running_version = self.rescue_version
            self._set_secondary("B %s (rejected)" % text(rejected), "rollback done")
            self._come_online("boot A %s after rollback" % text(self.running_version))
            self._set_state(ROLLED_BACK, 0, err, reason)
            self._boot_notify()

        self.sched.call_later(self.cfg.rollback_s, done, tag="session")

    def _on_confirm(self, payload):
        parts = parse_lp_strings(payload, 1)
        if parts is None:
            self._nack(CMD_OTA_CONFIRM, NACK_BAD_PAYLOAD)
            return
        version = parts[0]
        if self.state == CONFIRMED:
            if version == self.committed_version:
                self.log.event("OTA_CONFIRM duplicate for committed %s, journal not written again" % text(version))
                self._reply(CMD_OTA_CONFIRM, bytes([CONFIRM_CONFIRMED]))
            else:
                self._reply(CMD_OTA_CONFIRM, bytes([CONFIRM_NOT_IN_TRIAL]))
            return
        if self.state != TRIAL:
            self._reply(CMD_OTA_CONFIRM, bytes([CONFIRM_NOT_IN_TRIAL]))
            return
        if version != self.running_version:
            self._reply(CMD_OTA_CONFIRM, bytes([CONFIRM_VERSION_MISMATCH]))
            return
        if not self.tag_seen:
            self.log.event("OTA_CONFIRM before the confirm condition (+%.1f s of the trial): trial timer not restarted" % (
                self.clock.now() - self.trial_started))
            self._reply(CMD_OTA_CONFIRM, bytes([CONFIRM_SELFTEST_NOT_READY]))
            return
        self.sched.cancel("trial")
        self.clock.sleep(self.cfg.commit_ms / 1000.0)
        self.journal_writes += 1
        self.committed_version = version
        self.log.event("JOURNAL commit of %s written durably (%d ms, journal writes=%d)" % (
            text(version), self.cfg.commit_ms, self.journal_writes))
        self._set_secondary("A %s (no longer needed)" % text(self.rescue_version), "commit")
        self._set_state(CONFIRMED, 100, ERR_NONE, "OTA_CONFIRM after the confirm condition")
        self._reply(CMD_OTA_CONFIRM, bytes([CONFIRM_CONFIRMED]))
        self._notify()

    def _on_abort(self):
        if self.state in (DOWNLOADING, VERIFYING):
            if self.session["abort"]:
                self.log.event("OTA_ABORT again while the abort is pending: nothing more to do")
                return
            self.session["abort"] = True
            self.sched.cancel("session")
            self.log.event("OTA_ABORT in %s: abort flag set, stopping at the next chunk boundary" % state_name(self.state))
            self.sched.call_later(self.cfg.abort_ms / 1000.0, self._abort_done, tag="session")
            return
        self.log.event("OTA_ABORT ignored in %s: no flash change, current status repeated" % state_name(self.state))
        self._notify()

    def _abort_done(self):
        self._set_secondary("invalid", "invalidate after abort")
        self._set_state(IDLE, 0, ERR_ABORTED, "OTA_ABORT")
        self._notify()


class PtyTransport:
    def __init__(self, link, log):
        self.link = link
        self.log = log
        self.master, self.slave = os.openpty()
        tty.setraw(self.slave)
        attrs = termios.tcgetattr(self.slave)
        attrs[4] = attrs[5] = termios.B115200
        termios.tcsetattr(self.slave, termios.TCSANOW, attrs)
        os.set_blocking(self.master, False)
        self.slave_name = os.ttyname(self.slave)
        if os.path.lexists(link):
            if not os.path.islink(link):
                self.close_fds()
                raise RuntimeError("%s exists and is not a symlink, refusing to replace it" % link)
            os.unlink(link)
            log.event("Replaced stale symlink %s" % link)
        os.symlink(self.slave_name, link)
        self.created_link = True
        log.event("PTY ready: %s -> %s  (run: sudo ./OtaMgrSrv %s)" % (link, self.slave_name, link))
        self._warn_protected_symlink()

    def _warn_protected_symlink(self):
        if os.geteuid() == 0:
            return
        parent = os.path.dirname(os.path.abspath(self.link))
        mode = os.stat(parent).st_mode
        if mode & stat.S_ISVTX and mode & stat.S_IWOTH:
            self.log.event("WARNING: %s is in a sticky world-writable directory. With fs.protected_symlinks=1, "
                           "root (sudo ./OtaMgrSrv) cannot follow a symlink owned by another user. Run this simulator "
                           "with sudo too, or use a link outside /tmp, e.g. --pty $HOME/ttyPi" % self.link)

    def fileno(self):
        return self.master

    def read(self):
        try:
            return os.read(self.master, 4096)
        except BlockingIOError:
            return b""
        except OSError as exc:
            if exc.errno == errno.EIO:
                return b""
            raise

    def write(self, data):
        view = memoryview(data)
        flushed = False
        while view:
            try:
                n = os.write(self.master, view)
                view = view[n:]
            except BlockingIOError:
                if flushed:
                    self.log.event("TX %d bytes dropped: nobody reads the pty" % len(view))
                    return
                termios.tcflush(self.slave, termios.TCIFLUSH)
                flushed = True

    def close_fds(self):
        for fd in (self.master, self.slave):
            try:
                os.close(fd)
            except OSError:
                pass

    def close(self):
        try:
            if os.path.islink(self.link) and os.readlink(self.link) == self.slave_name:
                os.unlink(self.link)
                self.log.event("Removed symlink %s" % self.link)
        except OSError as exc:
            self.log.event("Could not remove %s: %s" % (self.link, exc))
        self.close_fds()


class SerialTransport:
    def __init__(self, device, log):
        self.log = log
        self.fd = os.open(device, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        try:
            attrs = termios.tcgetattr(self.fd)
            attrs[0] = 0
            attrs[1] = 0
            cflag = termios.CS8 | termios.CREAD | termios.CLOCAL
            attrs[2] = cflag
            attrs[3] = 0
            attrs[4] = attrs[5] = termios.B115200
            attrs[6][termios.VMIN] = 0
            attrs[6][termios.VTIME] = 0
            termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
            termios.tcflush(self.fd, termios.TCIOFLUSH)
        except termios.error:
            os.close(self.fd)
            raise
        log.event("Serial %s opened at 115200 8N1 raw, no flow control" % device)

    def fileno(self):
        return self.fd

    def read(self):
        try:
            return os.read(self.fd, 4096)
        except BlockingIOError:
            return b""

    def write(self, data):
        view = memoryview(data)
        deadline = time.monotonic() + 1.0
        while view:
            try:
                n = os.write(self.fd, view)
                view = view[n:]
            except BlockingIOError:
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    self.log.event("TX %d bytes dropped: serial write blocked for 1 s" % len(view))
                    return
                select.select([], [self.fd], [], remaining)

    def close(self):
        try:
            os.close(self.fd)
        except OSError:
            pass


def run_device(cfg, scenario):
    clock = Clock()
    log = Logger(clock, quiet=cfg.quiet)
    stop = {"flag": False, "sig": None}

    def on_signal(signum, _frame):
        stop["flag"] = True
        stop["sig"] = signum

    for sig in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
        signal.signal(sig, on_signal)
    try:
        transport = PtyTransport(cfg.pty, log) if cfg.pty else SerialTransport(cfg.dev, log)
    except (OSError, RuntimeError, termios.error) as exc:
        print("esp32_sim: cannot open transport: %s" % exc, file=sys.stderr)
        return 2
    sched = Scheduler(clock)
    sim = McuSim(cfg, scenario, transport.write, clock, sched, log)
    code = 0
    try:
        sim.start()
        while not stop["flag"]:
            sched.run_due()
            due = sched.next_due()
            timeout = 0.2 if due is None else max(0.0, min(0.2, due - clock.now()))
            try:
                ready, _, _ = select.select([transport.fileno()], [], [], timeout)
            except InterruptedError:
                continue
            if ready:
                sim.on_rx(transport.read())
    except OSError as exc:
        log.event("Transport error: %s" % exc)
        code = 1
    finally:
        if stop["sig"] is not None:
            log.event("Signal %d received, stopping (sessions=%d, journal commits=%d)" % (
                stop["sig"], sim.session_count, sim.journal_writes))
        transport.close()
    return code


SAMPLE_FRAMES = [
    ("0x32 GET_STATUS", CMD_GET_STATUS, b"", "AA 55 32 00 00 59 67"),
    ("0xB2 IDLE A.1 anchor", 0xB2, build_status(IDLE, 0, 0, b"A.1", b"anchor"),
     "AA 55 B2 0E 00 00 00 00 03 41 2E 31 06 61 6E 63 68 6F 72 D0 8D"),
    ("0x31 A.2 with URL", CMD_OTA_TRIGGER, lp(b"A.2") + lp(b"http://192.168.1.10:8000/manifest.json"),
     "AA 55 31 2B 00 03 41 2E 32 26 68 74 74 70 3A 2F 2F 31 39 32 2E 31 36 38 2E 31 2E 31 30 3A 38 30 30 30 "
     "2F 6D 61 6E 69 66 65 73 74 2E 6A 73 6F 6E A2 18"),
    ("0x31 A.2 default URL", CMD_OTA_TRIGGER, lp(b"A.2") + lp(b""), "AA 55 31 05 00 03 41 2E 32 00 5C 41"),
    ("0xB1 ACCEPTED", 0xB1, b"\x00", "AA 55 B1 01 00 00 95 34"),
    ("0xB1 BUSY", 0xB1, b"\x01", "AA 55 B1 01 00 01 B4 24"),
    ("0xB1 SAME_VERSION", 0xB1, b"\x02", "AA 55 B1 01 00 02 D7 14"),
    ("0xB1 BAD_PARAM", 0xB1, b"\x03", "AA 55 B1 01 00 03 F6 04"),
    ("0x71 DOWNLOADING 40% A.1", CMD_MCU_STATUS, build_status(DOWNLOADING, 40, 0, b"A.1", b"anchor"),
     "AA 55 71 0E 00 01 28 00 03 41 2E 31 06 61 6E 63 68 6F 72 A9 69"),
    ("0x71 TRIAL A.2", CMD_MCU_STATUS, build_status(TRIAL, 100, 0, b"A.2", b"anchor"),
     "AA 55 71 0E 00 04 64 00 03 41 2E 32 06 61 6E 63 68 6F 72 3F 73"),
    ("0x33 OTA_CONFIRM A.2", CMD_OTA_CONFIRM, lp(b"A.2"), "AA 55 33 04 00 03 41 2E 32 D9 F4"),
    ("0xB3 CONFIRMED", 0xB3, b"\x00", "AA 55 B3 01 00 00 FD D9"),
    ("0xB3 NOT_IN_TRIAL", 0xB3, b"\x01", "AA 55 B3 01 00 01 DC C9"),
    ("0xB3 VERSION_MISMATCH", 0xB3, b"\x02", "AA 55 B3 01 00 02 BF F9"),
    ("0xB3 SELFTEST_NOT_READY", 0xB3, b"\x03", "AA 55 B3 01 00 03 9E E9"),
    ("0x71 SWAP_REQUESTED A.1", CMD_MCU_STATUS, build_status(SWAP_REQUESTED, 100, 0, b"A.1", b"anchor"),
     "AA 55 71 0E 00 03 64 00 03 41 2E 31 06 61 6E 63 68 6F 72 4C CB"),
    ("0xB2 TRIAL A.2", 0xB2, build_status(TRIAL, 100, 0, b"A.2", b"anchor"),
     "AA 55 B2 0E 00 04 64 00 03 41 2E 32 06 61 6E 63 68 6F 72 15 CA"),
    ("0x71 CONFIRMED A.2", CMD_MCU_STATUS, build_status(CONFIRMED, 100, 0, b"A.2", b"anchor"),
     "AA 55 71 0E 00 05 64 00 03 41 2E 32 06 61 6E 63 68 6F 72 5E 08"),
    ("0x71 ROLLED_BACK A.1 err 9", CMD_MCU_STATUS, build_status(ROLLED_BACK, 0, 9, b"A.1", b"anchor"),
     "AA 55 71 0E 00 06 00 09 03 41 2E 31 06 61 6E 63 68 6F 72 40 27"),
    ("0x71 ERROR A.1 err 8", CMD_MCU_STATUS, build_status(ERROR, 0, 8, b"A.1", b"anchor"),
     "AA 55 71 0E 00 FF 00 08 03 41 2E 31 06 61 6E 63 68 6F 72 C6 93"),
    ("0x71 ERROR A.1 err 13", CMD_MCU_STATUS, build_status(ERROR, 0, 13, b"A.1", b"anchor"),
     "AA 55 71 0E 00 FF 00 0D 03 41 2E 31 06 61 6E 63 68 6F 72 67 9D"),
    ("0x51 OTA_ABORT", CMD_OTA_ABORT, b"", "AA 55 51 00 00 62 A5"),
    ("0x71 IDLE A.1 err 12", CMD_MCU_STATUS, build_status(IDLE, 0, 12, b"A.1", b"anchor"),
     "AA 55 71 0E 00 00 00 0C 03 41 2E 31 06 61 6E 63 68 6F 72 86 22"),
    ("0xFF NACK 0x31 bad CRC", CMD_NACK, b"\x31\x03", "AA 55 FF 02 00 31 03 0C A0"),
]


def hx(s):
    return bytes.fromhex(s)


class Harness:
    def __init__(self, scenario="normal", extra=None, manifest_dir=None):
        args = ["--scenario", scenario] + (extra or [])
        if manifest_dir:
            args += ["--manifest-dir", manifest_dir]
        self.cfg = finalize_cfg(build_parser().parse_args(args))
        self.clock = FakeClock()
        self.sched = Scheduler(self.clock)
        self.lines = []
        self.log = Logger(self.clock, sink=self.lines)
        self.tx = bytearray()
        self.sim = McuSim(self.cfg, Scenario(self.cfg.scenario), self.tx.extend, self.clock, self.sched, self.log)
        self.sim.start()
        self.take()

    def send(self, cmd, payload=b""):
        self.sched.advance(0.1)
        self.sim.on_rx(encode_frame(cmd, payload))

    def send_raw(self, raw):
        self.sched.advance(0.1)
        self.sim.on_rx(raw)

    def take(self):
        frames = split_frames(bytes(self.tx))
        self.tx.clear()
        return frames

    def take_raw(self):
        raw = bytes(self.tx)
        self.tx.clear()
        return raw

    def advance(self, seconds):
        self.sched.advance(seconds)

    def notes(self):
        return [(c, p) for c, p in self.take() if c == CMD_MCU_STATUS]

    def run_to_trial(self, version=b"A.2"):
        self.send(CMD_OTA_TRIGGER, lp(version) + lp(b""))
        self.advance(self.cfg.download_s + self.cfg.verify_s + self.cfg.swap_delay_s + self.cfg.swap_s + 3.0)


def run_selftest():
    results = []

    def check(name, cond, detail=""):
        results.append((name, bool(cond)))
        print("  [%s] %s%s" % ("PASS" if cond else "FAIL", name, "" if cond or not detail else "  -> " + detail))

    def st(state, progress, err, version=b"A.1"):
        return build_status(state, progress, err, version, b"anchor")

    print("== CRC")
    check("CRC16-CCITT-FALSE('123456789') == 0x29B1", crc16_ccitt_false(b"123456789") == 0x29B1,
          "got 0x%04X" % crc16_ccitt_false(b"123456789"))

    print("== Section 9 sample frames (encode and decode)")
    doc_text = None
    doc_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "platformAI", ".ai", "Tracking", "OTA_UART_Protocol.md")
    try:
        with open(doc_path, encoding="utf-8") as f:
            doc_text = f.read()
    except OSError:
        print("  (platformAI/.ai/Tracking/OTA_UART_Protocol.md not found, embedded vectors used without the doc cross-check)")
    for name, cmd, payload, expected in SAMPLE_FRAMES:
        raw = encode_frame(cmd, payload)
        ok = raw == hx(expected)
        parsed = FrameParser().push(raw, 0.0)
        ok_dec = len(parsed) == 1 and parsed[0][0] == "frame" and parsed[0][1] == cmd and parsed[0][2] == payload
        ok_doc = doc_text is None or expected in doc_text
        check("%s: encode %s, decode, in doc" % (name, expected[-5:]), ok and ok_dec and ok_doc,
              "encoded %s dec=%s doc=%s" % (hexs(raw), ok_dec, ok_doc))

    print("== Frame parser")
    good = hx("AA 55 71 0E 00 04 64 00 03 41 2E 32 06 61 6E 63 68 6F 72 3F 73")
    p = FrameParser()
    ev = p.push(hx("00 FF 12 AA") + good[:1] + good[1:], 0.0)
    check("noise and AA AA 55 resync", [e[0] for e in ev] == ["frame"])
    p = FrameParser()
    ev = p.push(good[:12], 0.0) + p.push(good, 1.0)
    check("truncated frame then valid frame (inter-byte timeout)", [e[0] for e in ev] == ["timeout", "frame"],
          str([e[0] for e in ev]))
    p = FrameParser()
    ev = p.push(hx("AA 55 71 01 02") + good, 0.0)
    check("LEN > 512 dropped, next frame decoded", [e[0] for e in ev] == ["len_error", "frame"])
    p = FrameParser()
    bad = good[:-1] + b"\x8C"
    ev = p.push(bad + good, 0.0)
    check("bad CRC dropped, next frame decoded", [e[0] for e in ev] == ["crc_error", "frame"])
    p = FrameParser()
    ev = p.push(good[:9], 0.0) + p.push(good[9:], 0.02)
    check("split frame within 50 ms reassembled", [e[0] for e in ev] == ["frame"])

    print("== 0x32 GET_STATUS")
    h = Harness()
    h.send(CMD_GET_STATUS)
    check("0x32 in IDLE -> exact sample 0xB2", h.take_raw() == hx(SAMPLE_FRAMES[1][3]))
    h.send(CMD_GET_STATUS, b"\x00")
    check("0x32 with payload -> NACK 0x01", h.take() == [(CMD_NACK, b"\x32\x01")])
    h.send(0x34)
    check("unknown 0x34 -> NACK 0x02", h.take() == [(CMD_NACK, b"\x34\x02")])
    h.send_raw(encode_frame(CMD_OTA_TRIGGER, lp(b"A.2") + lp(b""))[:-1] + b"\x00")
    check("0x31 with bad CRC -> exact sample NACK 0x03", h.take_raw() == hx("AA 55 FF 02 00 31 03 0C A0"))
    h.send(CMD_NACK, b"\x71\x03")
    check("NACK from the Pi is not answered", h.take() == [])

    print("== 0x31 OTA_TRIGGER")
    h = Harness()
    h.send(CMD_OTA_TRIGGER, lp(b"A.1") + lp(b""))
    check("running version -> SAME_VERSION exact", h.take_raw() == hx("AA 55 B1 01 00 02 D7 14"))
    h.send(CMD_OTA_TRIGGER, lp(b"") + lp(b""))
    check("empty version -> BAD_PARAM exact", h.take_raw() == hx("AA 55 B1 01 00 03 F6 04"))
    h.send(CMD_OTA_TRIGGER, lp(b"A.2") + b"\x09ab")
    check("url_len overrun -> NACK 0x01", h.take() == [(CMD_NACK, b"\x31\x01")])
    h.send(CMD_OTA_TRIGGER, lp(b"A.2") + lp(b"") + b"\x00")
    check("trailing byte -> NACK 0x01", h.take() == [(CMD_NACK, b"\x31\x01")])
    h.send(CMD_OTA_TRIGGER, lp(b"A.2") + lp(b"http://192.168.1.10:8000/manifest.json"))
    frames = h.take()
    check("new version -> ACCEPTED then 0x71 DOWNLOADING 0%",
          frames == [(0xB1, b"\x00"), (CMD_MCU_STATUS, st(DOWNLOADING, 0, 0))], str(frames))
    h.send(CMD_OTA_TRIGGER, lp(b"A.2") + lp(b""))
    check("retry with url_len 0 = same effective default URL -> ACCEPTED, no new session",
          h.take() == [(0xB1, b"\x00")] and h.sim.session_count == 1)
    h.send(CMD_OTA_TRIGGER, lp(b"A.2") + lp(b"http://other/manifest.json"))
    check("same version, other URL -> BUSY", h.take() == [(0xB1, b"\x01")])
    h.send(CMD_OTA_TRIGGER, lp(b"A.3") + lp(b""))
    check("other version during session -> BUSY", h.take() == [(0xB1, b"\x01")])
    h.advance(4.6)
    notes = h.notes()
    check("DOWNLOADING 40% notification is the exact sample",
          any(encode_frame(c, p) == hx(SAMPLE_FRAMES[8][3]) for c, p in notes), str(notes))
    h.advance(6.0)
    h.advance(1.0)
    raw = h.take_raw()
    check("VERIFYING then SWAP_REQUESTED exact sample", hx(SAMPLE_FRAMES[15][3]) in raw
          and encode_frame(CMD_MCU_STATUS, st(VERIFYING, 100, 0)) in raw)
    h.advance(0.6)
    h.send(CMD_GET_STATUS)
    check("0x32 during the swap reboot is not answered", h.take() == [])
    h.advance(5.0)
    check("boot B -> 0x71 TRIAL exact sample", h.take_raw() == hx(SAMPLE_FRAMES[9][3]))
    h.send(CMD_OTA_TRIGGER, lp(b"A.2") + lp(b""))
    check("retry in TRIAL -> ACCEPTED, no second download",
          h.take() == [(0xB1, b"\x00")] and h.sim.session_count == 1 and h.sim.state == TRIAL)
    h.send(CMD_GET_STATUS)
    check("0xB2 in TRIAL exact sample", h.take_raw() == hx(SAMPLE_FRAMES[16][3]))

    h = Harness(scenario="bad-param")
    h.send(CMD_OTA_TRIGGER, lp(b"A.2") + lp(b""))
    check("scenario bad-param -> BAD_PARAM", h.take() == [(0xB1, b"\x03")])

    print("== 0x33 OTA_CONFIRM")
    h = Harness()
    h.send(CMD_OTA_CONFIRM, lp(b"A.2"))
    check("in IDLE -> NOT_IN_TRIAL exact", h.take_raw() == hx("AA 55 B3 01 00 01 DC C9"))
    h.send(CMD_OTA_CONFIRM, b"\x05A")
    check("malformed -> NACK 0x01", h.take() == [(CMD_NACK, b"\x33\x01")])
    h.run_to_trial()
    h.take()
    h.send(CMD_OTA_CONFIRM, lp(b"A.9"))
    check("TRIAL, wrong version -> VERSION_MISMATCH exact", h.take_raw() == hx("AA 55 B3 01 00 02 BF F9"))
    h.advance(8.0)
    h.send(CMD_OTA_CONFIRM, lp(b"A.2"))
    check("TRIAL before Tag frame -> SELFTEST_NOT_READY exact",
          h.take_raw() == hx("AA 55 B3 01 00 03 9E E9") and h.sim.journal_writes == 0)
    h.advance(8.0)
    h.send(CMD_OTA_CONFIRM, lp(b"A.2"))
    raw = h.take_raw()
    check("after Tag frame -> 0xB3 CONFIRMED then 0x71 CONFIRMED exact",
          raw == hx("AA 55 B3 01 00 00 FD D9") + hx(SAMPLE_FRAMES[17][3]), hexs(raw))
    h.send(CMD_OTA_CONFIRM, lp(b"A.2"))
    check("duplicate 0x33 -> CONFIRMED, journal written once",
          h.take() == [(0xB3, b"\x00")] and h.sim.journal_writes == 1)
    h.send(CMD_OTA_CONFIRM, lp(b"A.3"))
    check("CONFIRMED, other version -> NOT_IN_TRIAL", h.take() == [(0xB3, b"\x01")])
    h.advance(200.0)
    h.send(CMD_GET_STATUS)
    check("CONFIRMED kept after the session, no rollback",
          h.take() == [(0xB2, st(CONFIRMED, 100, 0, b"A.2"))])
    h.send(CMD_OTA_TRIGGER, lp(b"A.2") + lp(b""))
    check("after CONFIRMED, 0x31 for the running version -> SAME_VERSION", h.take() == [(0xB1, b"\x02")])

    h = Harness(scenario="tag-ready-immediately")
    h.run_to_trial()
    h.take()
    h.send(CMD_OTA_CONFIRM, lp(b"A.2"))
    check("tag-ready-immediately: first 0x33 -> CONFIRMED", h.take()[0] == (0xB3, b"\x00"))

    h = Harness(scenario="lose-b3-once,tag-ready-immediately")
    h.run_to_trial()
    h.take()
    h.send(CMD_OTA_CONFIRM, lp(b"A.2"))
    first = h.take()
    h.send(CMD_OTA_CONFIRM, lp(b"A.2"))
    second = h.take()
    check("lose-b3-once: first 0xB3 dropped, retry answered CONFIRMED, one journal write",
          first == [(CMD_MCU_STATUS, st(CONFIRMED, 100, 0, b"A.2"))] and second == [(0xB3, b"\x00")]
          and h.sim.journal_writes == 1, "%s %s" % (first, second))

    print("== Trial timer and rollback")
    h = Harness(scenario="no-tag")
    h.run_to_trial()
    h.take()
    trial_t = h.sim.trial_started
    for _ in range(8):
        h.advance(10.0)
        h.send(CMD_OTA_CONFIRM, lp(b"A.2"))
        if h.sim.state != TRIAL:
            break
    replies = [f for f in h.take() if f[0] == 0xB3]
    check("no-tag: every 0x33 -> SELFTEST_NOT_READY", replies and all(p == b"\x03" for _, p in replies))
    h.advance(trial_t + 90.0 - h.clock.now() - 0.5)
    check("no-tag: still TRIAL at 89.5 s (timer not restarted by 0x33)", h.sim.state == TRIAL)
    h.advance(1.0)
    check("no-tag: offline at 90 s (rollback reboot)", h.sim.offline)
    h.advance(h.cfg.rollback_s + 0.1)
    check("no-tag: 0x71 ROLLED_BACK A.1 err 9 exact sample", h.take_raw() == hx(SAMPLE_FRAMES[18][3]))
    h.advance(60.0)
    h.send(CMD_GET_STATUS)
    check("ROLLED_BACK kept after the session", h.take() == [(0xB2, st(ROLLED_BACK, 0, 9))])
    h.send(CMD_OTA_CONFIRM, lp(b"A.2"))
    check("0x33 after rollback -> NOT_IN_TRIAL", h.take() == [(0xB3, b"\x01")])
    h.send(CMD_OTA_TRIGGER, lp(b"A.2") + lp(b""))
    check("next 0x31 after ROLLED_BACK -> ACCEPTED, new session",
          h.take()[0] == (0xB1, b"\x00") and h.sim.session_count == 2 and h.sim.state == DOWNLOADING)

    h = Harness(scenario="err=9")
    h.run_to_trial()
    h.advance(h.cfg.selftest_fail_s + h.cfg.rollback_s + 0.5)
    check("err=9: ROLLED_BACK err 9 after self-test failure", h.sim.state == ROLLED_BACK and h.sim.err == 9
          and h.sim.running_version == b"A.1")

    h = Harness(scenario="err=11")
    h.run_to_trial()
    check("err=11: ROLLED_BACK err 11, A still running",
          h.sim.state == ROLLED_BACK and h.sim.err == 11 and h.sim.running_version == b"A.1")

    print("== Pre-swap errors (err=N)")
    for err in PRE_SWAP_ERRS:
        h = Harness(scenario="err=%d" % err)
        h.run_to_trial()
        notes = h.notes()
        swap = any(parse_status(p)["state"] == SWAP_REQUESTED for _, p in notes)
        last = parse_status(notes[-1][1]) if notes else None
        check("err=%d (%s, %s): 0x71 ERROR err %d, no swap, Secondary invalidated" % (
            err, ERR_NAMES[err], h.sim.sc.err_phase, err),
            last is not None and last["state"] == ERROR and last["err"] == err and not swap
            and h.sim.secondary == "invalid" and h.sim.running_version == b"A.1")
    h = Harness(scenario="err=8")
    h.run_to_trial()
    h.take()
    h.send(CMD_GET_STATUS)
    check("err=8 0xB2 keeps ERROR err 8", h.take() == [(0xB2, st(ERROR, 0, 8))])
    h = Harness(scenario="err=13")
    h.send(CMD_OTA_TRIGGER, lp(b"A.2") + lp(b""))
    h.advance(20.0)
    check("err=13 0x71 ERROR exact sample", h.take_raw().endswith(hx(SAMPLE_FRAMES[20][3])))

    print("== 0x51 OTA_ABORT")
    h = Harness()
    h.send(CMD_OTA_TRIGGER, lp(b"A.2") + lp(b""))
    h.advance(3.0)
    h.take()
    h.send(CMD_OTA_ABORT)
    check("abort in DOWNLOADING: no immediate 0x71 (waits for the chunk boundary)", h.take() == [])
    h.send(CMD_OTA_TRIGGER, lp(b"A.2") + lp(b""))
    check("0x31 while the abort is pending -> BUSY", h.take() == [(0xB1, b"\x01")])
    h.advance(1.0)
    check("abort done: 0x71 IDLE err 12 exact sample, Secondary invalidated",
          h.take_raw() == hx(SAMPLE_FRAMES[22][3]) and h.sim.secondary == "invalid")
    h.advance(30.0)
    check("no download progress after the abort", h.take() == [])
    h.send(CMD_OTA_ABORT)
    check("abort in IDLE: current status repeated, err 12 kept", h.take() == [(CMD_MCU_STATUS, st(IDLE, 0, 12))])

    h = Harness()
    h.send(CMD_OTA_TRIGGER, lp(b"A.2") + lp(b""))
    h.advance(10.6)
    h.take()
    h.send(CMD_OTA_ABORT)
    h.advance(1.0)
    check("abort in VERIFYING -> IDLE err 12", h.notes() == [(CMD_MCU_STATUS, st(IDLE, 0, 12))])

    h = Harness()
    h.run_to_trial()
    h.take()
    secondary = h.sim.secondary
    h.send(CMD_OTA_ABORT)
    check("abort in TRIAL ignored: TRIAL repeated, rescue image untouched",
          h.take() == [(CMD_MCU_STATUS, st(TRIAL, 100, 0, b"A.2"))] and h.sim.secondary == secondary
          and h.sim.state == TRIAL)

    h = Harness(scenario="err=8")
    h.run_to_trial()
    h.take()
    h.send(CMD_OTA_ABORT)
    check("abort in ERROR ignored: same state and same err", h.take() == [(CMD_MCU_STATUS, st(ERROR, 0, 8))])

    h = Harness(extra=["--swap-delay-s", "3"])
    h.send(CMD_OTA_TRIGGER, lp(b"A.2") + lp(b""))
    h.advance(11.7)
    h.take()
    h.send(CMD_OTA_ABORT)
    check("abort in SWAP_REQUESTED ignored", h.take() == [(CMD_MCU_STATUS, st(SWAP_REQUESTED, 100, 0))])

    print("== Frame-level scenarios")
    h = Harness(scenario="drop-swap-requested")
    h.run_to_trial()
    states = [parse_status(p)["state"] for _, p in h.notes()]
    check("drop-swap-requested: no 0x71 SWAP_REQUESTED, TRIAL still reported",
          SWAP_REQUESTED not in states and TRIAL in states, str(states))
    h = Harness(scenario="repeat-trial")
    h.run_to_trial()
    h.take()
    h.advance(16.0)
    check("repeat-trial: TRIAL repeated every 5 s", len(h.notes()) == 3)
    h = Harness(scenario="never-return")
    h.run_to_trial()
    h.take()
    h.advance(400.0)
    h.send(CMD_GET_STATUS)
    check("never-return: silent after SWAP_REQUESTED", h.take() == [] and h.sim.offline)
    h = Harness(scenario="bad-crc-once")
    h.send(CMD_GET_STATUS)
    raw1 = h.take_raw()
    h.send(CMD_GET_STATUS)
    raw2 = h.take_raw()
    check("bad-crc-once: first reply CRC corrupted, second correct",
          raw1 != hx(SAMPLE_FRAMES[1][3]) and raw1[:-2] == raw2[:-2] and raw2 == hx(SAMPLE_FRAMES[1][3]))
    h = Harness(scenario="split-frame")
    h.send(CMD_GET_STATUS)
    check("split-frame: reply bytes unchanged", h.take_raw() == hx(SAMPLE_FRAMES[1][3]))
    h = Harness(scenario="truncated-then-valid")
    h.run_to_trial()
    raw = h.take_raw()
    trial = hx(SAMPLE_FRAMES[9][3])
    check("truncated-then-valid: 12 truncated bytes then a valid 0x71 TRIAL",
          raw.endswith(trial[:12] + trial) or (trial[:12] in raw and raw.endswith(trial)))

    print("== --manifest-dir real checks")
    with tempfile.TemporaryDirectory() as tmp:
        expectations = [("valid", None), ("bad-sha", 8), ("not-esp", 13), ("wrong-role", 4), ("wrong-version", 5),
                        ("size-mismatch", 6), ("too-big", 6), ("manifest-role", 4)]
        for kind, err in expectations:
            d = os.path.join(tmp, kind)
            make_fixture(d, kind, "anchor", "A.2", 65536, DEFAULT_SLOT_SIZE)
            h = Harness(manifest_dir=d)
            h.run_to_trial()
            if err is None:
                check("fixture valid: reaches TRIAL A.2", h.sim.state == TRIAL and h.sim.running_version == b"A.2")
            else:
                check("fixture %s: ERROR err %d" % (kind, err), h.sim.state == ERROR and h.sim.err == err,
                      "state=%s err=%d" % (state_name(h.sim.state), h.sim.err))
        d = os.path.join(tmp, "manifest-version")
        make_fixture(d, "manifest-version", "anchor", "A.2", 65536, DEFAULT_SLOT_SIZE)
        h = Harness(manifest_dir=d)
        h.send(CMD_OTA_TRIGGER, lp(b"A.2") + lp(b""))
        check("fixture manifest-version: BAD_PARAM before answering", h.take() == [(0xB1, b"\x03")])
        h = Harness(manifest_dir=os.path.join(tmp, "missing"))
        h.run_to_trial()
        check("missing manifest: ERROR err 2", h.sim.state == ERROR and h.sim.err == 2)
        d = os.path.join(tmp, "broken")
        os.makedirs(d)
        with open(os.path.join(d, "manifest.json"), "w") as f:
            f.write("{not json")
        h = Harness(manifest_dir=d)
        h.run_to_trial()
        check("broken manifest: ERROR err 3", h.sim.state == ERROR and h.sim.err == 3)

    print("== Scenario parsing")
    bad_specs = ["err=12", "err=0", "err=8@verify", "no-tag,normal", "bogus", "err=4@download"]
    rejected = 0
    for spec in bad_specs:
        try:
            Scenario(spec)
        except ValueError:
            rejected += 1
    check("invalid scenario specs rejected (%s)" % ", ".join(bad_specs), rejected == len(bad_specs))
    check("err=4@verify accepted", Scenario("err=4@verify").err_phase == "verify")

    passed = sum(1 for _, ok in results if ok)
    failed = len(results) - passed
    print("SELFTEST %s: %d passed, %d failed, %d total" % ("PASS" if failed == 0 else "FAIL", passed, failed,
                                                         len(results)))
    return 0 if failed == 0 else 1


def build_parser():
    p = argparse.ArgumentParser(description="ESP32 MCU simulator for the eCall OTA UART protocol v1.3")
    transport = p.add_mutually_exclusive_group()
    transport.add_argument("--pty", metavar="LINK", help="create a pty and a symlink LINK to its slave")
    transport.add_argument("--dev", metavar="DEVICE", help="open a real serial device (115200 8N1 raw)")
    p.add_argument("--selftest", action="store_true", help="run offline checks and exit")
    p.add_argument("--make-fixture", metavar="DIR", help="write manifest.json and an image into DIR and exit")
    p.add_argument("--fixture-kind", choices=FIXTURE_KINDS, default="valid")
    p.add_argument("--fixture-version", default="A.2")
    p.add_argument("--fixture-size", type=int, default=65536)
    p.add_argument("--role", choices=ROLES, default="anchor")
    p.add_argument("--version", default="A.1", help="running version (default A.1)")
    p.add_argument("--project-name", default=None, help="expected app descriptor project (default uwb_swap_<role>)")
    p.add_argument("--default-url", default=DEFAULT_URL, help="manifest URL used when url_len is 0 (NVS default)")
    p.add_argument("--scenario", default="normal", help="comma separated scenario list")
    p.add_argument("--manifest-dir", default=None, help="read manifest.json and the image from DIR")
    p.add_argument("--slot-size", type=int, default=DEFAULT_SLOT_SIZE)
    p.add_argument("--download-s", type=float, default=10.0)
    p.add_argument("--verify-s", type=float, default=1.0)
    p.add_argument("--swap-delay-s", type=float, default=0.5, help="time in SWAP_REQUESTED before the reboot")
    p.add_argument("--swap-s", type=float, default=5.0, help="reboot gap of the swap A->B (real: about 23 s)")
    p.add_argument("--rollback-s", type=float, default=None, help="reboot gap of the rollback (default: --swap-s)")
    p.add_argument("--trial-timeout-s", type=float, default=90.0)
    p.add_argument("--confirm-ready-after-s", type=float, default=15.0, help="Tag frame seen after N s of TRIAL")
    p.add_argument("--selftest-fail-s", type=float, default=5.0, help="err=9: self-test fails N s into TRIAL")
    p.add_argument("--commit-ms", type=int, default=50, help="durable journal commit time for 0x33")
    p.add_argument("--abort-ms", type=int, default=200, help="time to reach the next chunk boundary on 0x51")
    p.add_argument("--split-gap-ms", type=int, default=20, help="split-frame gap (Pi inter-byte timeout is 50 ms)")
    p.add_argument("--truncate-gap-ms", type=int, default=1000, help="truncated-then-valid gap")
    p.add_argument("--diag", action="store_true", help="unsolicited 0xB2 every second")
    p.add_argument("--quiet", action="store_true", help="no frame lines, state transitions and actions only")
    return p


def finalize_cfg(cfg):
    if cfg.rollback_s is None:
        cfg.rollback_s = cfg.swap_s
    return cfg


def main(argv=None):
    parser = build_parser()
    cfg = finalize_cfg(parser.parse_args(argv))
    if cfg.selftest:
        return run_selftest()
    if cfg.make_fixture:
        try:
            manifest = make_fixture(cfg.make_fixture, cfg.fixture_kind, cfg.role, cfg.fixture_version,
                                    cfg.fixture_size, cfg.slot_size)
        except (OSError, ValueError) as exc:
            print("esp32_sim: fixture failed: %s" % exc, file=sys.stderr)
            return 2
        print("Fixture '%s' written to %s:\n%s" % (cfg.fixture_kind, cfg.make_fixture, json.dumps(manifest, indent=2)))
        return 0
    try:
        scenario = Scenario(cfg.scenario)
    except ValueError as exc:
        parser.error(str(exc))
    for name in ("download_s", "verify_s", "swap_delay_s", "swap_s", "rollback_s", "trial_timeout_s",
                 "confirm_ready_after_s", "selftest_fail_s"):
        if getattr(cfg, name) < 0:
            parser.error("--%s must not be negative" % name.replace("_", "-"))
    if len(cfg.version.encode()) == 0 or len(cfg.version.encode()) > 255:
        parser.error("--version must be 1..255 bytes")
    if not cfg.pty and not cfg.dev:
        parser.error("one of --pty, --dev, --selftest or --make-fixture is required")
    return run_device(cfg, scenario)


if __name__ == "__main__":
    sys.exit(main())
