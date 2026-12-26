#!/usr/bin/env python3
"""Small QEMU test harness for Lumen OS (QMP over unix socket)."""
import json
import os
import shutil
import socket
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build")
QEMU = "qemu-system-x86_64"


class VM:
    def __init__(self, iso=None, mem="256M", extra=None, headless=True, name="monitor"):
        self.iso = iso or os.path.join(BUILD, "LumenOS.iso")
        self.serial_log = os.path.join(BUILD, "serial.log")
        self.qmp_sock = os.path.join(BUILD, name + ".qmp")
        self.mon_sock = os.path.join(BUILD, name + ".sock")
        for p in (self.qmp_sock, self.mon_sock, self.serial_log):
            if os.path.exists(p):
                os.remove(p)
        args = [QEMU, "-cdrom", self.iso, "-m", mem, "-rtc", "base=localtime",
                "-serial", "file:" + self.serial_log,
                "-qmp", "unix:%s,server,nowait" % self.qmp_sock,
                "-monitor", "unix:%s,server,nowait" % self.mon_sock,
                "-no-reboot", "-no-shutdown", "-S"]
        if headless:
            args += ["-display", "none"]
        if extra:
            args += extra
        self.proc = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        self.qmp = None
        self._connect()
        self.qmp_cmd("cont")

    def _connect(self):
        deadline = time.time() + 10
        while not os.path.exists(self.qmp_sock):
            if time.time() > deadline:
                raise RuntimeError("qmp socket did not appear")
            time.sleep(0.05)
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.connect(self.qmp_sock)
        self.qmp = s.makefile("rwb", buffering=0)
        self._read_msg()
        self.qmp_cmd("qmp_capabilities")

    def _read_msg(self):
        while True:
            line = self.qmp.readline()
            if not line:
                raise RuntimeError("qmp closed")
            msg = json.loads(line.decode())
            if "event" in msg:
                continue
            return msg

    def qmp_cmd(self, cmd, args=None):
        req = {"execute": cmd}
        if args:
            req["arguments"] = args
        self.qmp.write((json.dumps(req) + "\n").encode())
        return self._read_msg()

    def hmp(self, line):
        return self.qmp_cmd("human-monitor-command", {"command-line": line})

    def shot(self, name):
        ppm = os.path.join(BUILD, name + ".ppm")
        png = os.path.join(BUILD, name + ".png")
        r = self.qmp_cmd("screendump", {"filename": ppm})
        if "error" in r:
            raise RuntimeError("screendump failed: %s" % r)
        from PIL import Image
        im = Image.open(ppm)
        im.save(png)
        os.remove(ppm)
        return png

    def serial(self):
        if not os.path.exists(self.serial_log):
            return ""
        with open(self.serial_log, "rb") as f:
            return f.read().decode("utf-8", "replace")

    def wait_serial(self, needle, timeout=30):
        deadline = time.time() + timeout
        while time.time() < deadline:
            if needle in self.serial():
                return True
            time.sleep(0.1)
        return False

    def key(self, qcode, down=True):
        self.qmp_cmd("input-send-event", {"events": [
            {"type": "key", "data": {"down": down, "key": {"type": "qcode", "data": qcode}}}]})

    def press(self, qcode, hold=0.05):
        self.key(qcode, True)
        time.sleep(hold)
        self.key(qcode, False)
        time.sleep(0.03)

    def type_text(self, text):
        shift_map = {
            "!": "shift-1", "@": "shift-2", "#": "shift-3", "$": "shift-4", "%": "shift-5",
            "^": "shift-6", "&": "shift-7", "*": "shift-8", "(": "shift-9", ")": "shift-0",
            "_": "shift-minus", "+": "shift-equal", ":": "shift-semicolon", '"': "shift-apostrophe",
            "<": "shift-comma", ">": "shift-dot", "?": "shift-slash", "~": "shift-grave",
            " ": "spc", "\n": "ret", ".": "dot", ",": "comma", "-": "minus", "=": "equal",
            "/": "slash", ";": "semicolon", "'": "apostrophe", "[": "bracket_left",
            "]": "bracket_right", "\\": "backslash", "`": "grave",
        }
        plain = set("abcdefghijklmnopqrstuvwxyz0123456789")
        for ch in text:
            if ch in plain:
                self.press(ch)
            elif ch.isupper() and ch.lower() in plain:
                self.key("shift", True); self.press(ch.lower()); self.key("shift", False)
            elif ch in shift_map:
                q = shift_map[ch]
                if q.startswith("shift-"):
                    self.key("shift", True); self.press(q[6:]); self.key("shift", False)
                else:
                    self.press(q)
            else:
                # non-ascii: typed by keycode sequence is layout dependent, skip via direct helper
                raise ValueError("cannot type char: %r" % ch)
            time.sleep(0.02)

    def mouse_move(self, dx, dy, steps=8):
        for _ in range(steps):
            self.qmp_cmd("input-send-event", {"events": [
                {"type": "rel", "data": {"axis": "x", "value": int(round(dx / steps))}},
                {"type": "rel", "data": {"axis": "y", "value": int(round(dy / steps))}}]})
            time.sleep(0.02)

    def mouse_to(self, x, y, cur=(0, 0)):
        self.mouse_move(x - cur[0], y - cur[1], steps=12)
        return (x, y)

    def click(self, x, y, cur=(0, 0), button="left"):
        self.mouse_move(x - cur[0], y - cur[1], steps=12)
        time.sleep(0.1)
        self.qmp_cmd("input-send-event", {"events": [
            {"type": "btn", "data": {"down": True, "button": button}}]})
        time.sleep(0.08)
        self.qmp_cmd("input-send-event", {"events": [
            {"type": "btn", "data": {"down": False, "button": button}}]})
        time.sleep(0.3)
        return (x, y)

    def freeze(self):
        self.press("f12")
        time.sleep(0.75)

    def unfreeze(self):
        self.press("f12")
        time.sleep(0.15)

    def stable_shot(self, name):
        self.freeze()
        p = self.shot(name)
        self.unfreeze()
        return p

    def stop(self):
        try:
            self.proc.terminate()
            self.proc.wait(timeout=3)
        except Exception:
            self.proc.kill()


if __name__ == "__main__":
    vm = VM()
    ok = vm.wait_serial("milestone 1 ok", timeout=25)
    print("boot ok:", ok)
    print(vm.serial()[-1500:])
    if ok:
        p = vm.shot("milestone1")
        print("screenshot:", p)
    vm.stop()
