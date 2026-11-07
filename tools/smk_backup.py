#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Full flash backup of an SMK-37 Elite, before anything is installed (Windows, run as administrator).

The steps (docs: github.com/genkigenki/fm1-to-smk37, 02-update-and-recovery.md, method A):
  1. Ask the keyboard who it is. Anything but an SMK-37 Elite: stop.
  2. The check step of an update, with our package: the keyboard's own firmware reads the package and restarts
     into our update loader. The firmware itself is not rewritten.
  3. Tell the loader to restart into the chip's built-in bootloader (a USB disk named "WL82 UBOOT").
  4. jl-uboot-tool reads the whole flash, twice. Only "read": nothing is erased or written to the flash.
  5. Check: both 1 MiB, both identical, "trimdat" (the keyboard's calibration) where it belongs. Two copies.

Each MIDI step runs in its own short process: Windows' MIDI list can go stale in a process while USB devices change.
Needs next to it: fm1_install.py, jl-uboot-tool/, deps/ (crcmod pyyaml pycryptodomex tqdm), the package.
"""
import ctypes
import hashlib
import os
import queue
import re
import shutil
import subprocess
import sys
import threading
import time
from ctypes import wintypes
from pathlib import Path

HERE = Path(__file__).resolve().parent
PACKAGE = HERE / "bbl-jam-box-smk37-elite.fwsc"
TOOL = HERE / "jl-uboot-tool" / "jluboottool.py"
DEPS = HERE / "deps"
LOG = HERE / "backup-log.txt"
DUMP1, DUMP2 = HERE / "elite-dump-1.bin", HERE / "elite-dump-2.bin"
FINAL = "SMK37-Elite-full-flash-backup.bin"
MODEL = "SMK-37 Elite"
UBOOT_KEY = bytes([0xF0, 0x22, 0x24, 0x35, 0x7D, 0xF7])
SIZE = 0x100000
TRIM_OFF, TRIM = 0xC1224, b"trimdat"

sys.path.insert(0, str(HERE))
import fm1_install as I  # noqa: E402


# ------------------------------------------------------------- Windows MIDI ---
class MIDIHDR(ctypes.Structure):
    _fields_ = [("lpData", ctypes.c_void_p), ("dwBufferLength", wintypes.DWORD), ("dwBytesRecorded", wintypes.DWORD),
                ("dwUser", ctypes.c_size_t), ("dwFlags", wintypes.DWORD), ("lpNext", ctypes.c_void_p),
                ("reserved", ctypes.c_size_t), ("dwOffset", wintypes.DWORD), ("dwReserved", ctypes.c_size_t * 8)]


class INCAPS(ctypes.Structure):
    _fields_ = [("wMid", wintypes.WORD), ("wPid", wintypes.WORD), ("vDriverVersion", wintypes.UINT),
                ("szPname", wintypes.WCHAR * 32), ("dwSupport", wintypes.DWORD)]


class OUTCAPS(ctypes.Structure):
    _fields_ = [("wMid", wintypes.WORD), ("wPid", wintypes.WORD), ("vDriverVersion", wintypes.UINT),
                ("szPname", wintypes.WCHAR * 32), ("wTechnology", wintypes.WORD), ("wVoices", wintypes.WORD),
                ("wNotes", wintypes.WORD), ("wChannelMask", wintypes.WORD), ("dwSupport", wintypes.DWORD)]


MIDIINPROC = ctypes.WINFUNCTYPE(None, ctypes.c_void_p, wintypes.UINT, ctypes.c_size_t, ctypes.c_size_t, ctypes.c_size_t)
CALLBACK_FUNCTION, MIM_LONGDATA, MHDR_DONE = 0x30000, 0x3C4, 1


def winmm():
    w = ctypes.windll.winmm
    hsz = [ctypes.c_void_p, ctypes.POINTER(MIDIHDR), wintypes.UINT]
    w.midiInGetDevCapsW.argtypes = [ctypes.c_size_t, ctypes.POINTER(INCAPS), wintypes.UINT]
    w.midiOutGetDevCapsW.argtypes = [ctypes.c_size_t, ctypes.POINTER(OUTCAPS), wintypes.UINT]
    w.midiInOpen.argtypes = [ctypes.POINTER(ctypes.c_void_p), wintypes.UINT, MIDIINPROC, ctypes.c_size_t, wintypes.DWORD]
    w.midiOutOpen.argtypes = [ctypes.POINTER(ctypes.c_void_p), wintypes.UINT, ctypes.c_size_t, ctypes.c_size_t, wintypes.DWORD]
    for f in ("midiInPrepareHeader", "midiInUnprepareHeader", "midiInAddBuffer",
              "midiOutPrepareHeader", "midiOutUnprepareHeader", "midiOutLongMsg"):
        getattr(w, f).argtypes = hsz
    for f in ("midiInStart", "midiInStop", "midiInReset", "midiInClose", "midiOutClose", "midiOutReset"):
        getattr(w, f).argtypes = [ctypes.c_void_p]
    return w


class SysexJoin:
    """whole SysEx messages out of the buffers Windows hands over"""

    def __init__(self, emit):
        self.emit, self.cur = emit, None

    def feed(self, data):
        for b in data:
            if b == 0xF0:
                self.cur = bytearray([b])
            elif self.cur is not None and b < 0x80:
                self.cur.append(b)
            elif self.cur is not None and b == 0xF7:
                self.cur.append(b)
                self.emit(bytes(self.cur))
                self.cur = None
            elif b < 0xF8:                                  # (another status byte: a broken message)
                self.cur = None


class WinLink:
    NBUF, BUFSZ = 16, 2048

    def __init__(self, backend, in_name, out_name):
        self.backend, self.name, self.w = backend, in_name, backend.w
        self.q, self.requeue = queue.Queue(), queue.Queue()
        self.closing = False
        self.join = SysexJoin(self.q.put)
        self.hin, self.hout = ctypes.c_void_p(), ctypes.c_void_p()
        self.cb = MIDIINPROC(self._cb)
        if self.w.midiInOpen(ctypes.byref(self.hin), backend.index(in_name, True), self.cb, 0, CALLBACK_FUNCTION):
            raise OSError("cannot open the MIDI input (another program using it?)")
        if self.w.midiOutOpen(ctypes.byref(self.hout), backend.index(out_name, False), 0, 0, 0):
            self.w.midiInClose(self.hin)
            raise OSError("cannot open the MIDI output (another program using it?)")
        self.bufs = [ctypes.create_string_buffer(self.BUFSZ) for _ in range(self.NBUF)]
        self.hdrs = [MIDIHDR(lpData=ctypes.cast(b, ctypes.c_void_p), dwBufferLength=self.BUFSZ) for b in self.bufs]
        for h in self.hdrs:
            self.w.midiInPrepareHeader(self.hin, ctypes.byref(h), ctypes.sizeof(h))
            self.w.midiInAddBuffer(self.hin, ctypes.byref(h), ctypes.sizeof(h))
        self.worker = threading.Thread(target=self._readd, daemon=True)
        self.worker.start()
        self.w.midiInStart(self.hin)
        time.sleep(I.DELAY["open"])

    def _cb(self, _h, msg, _inst, p1, _p2):                 # (Windows forbids MIDI calls in here: the worker re-adds)
        if msg == MIM_LONGDATA and not self.closing:
            hdr = ctypes.cast(p1, ctypes.POINTER(MIDIHDR)).contents
            self.join.feed(ctypes.string_at(hdr.lpData, hdr.dwBytesRecorded))
            self.requeue.put(p1)

    def _readd(self):
        while True:
            p = self.requeue.get()
            if p is None or self.closing:
                return
            self.w.midiInAddBuffer(self.hin, ctypes.cast(p, ctypes.POINTER(MIDIHDR)), ctypes.sizeof(MIDIHDR))

    @property
    def lost(self):
        return False                                        # (the list can be stale here; a silence ends it: serve's idle)

    def send(self, pkt):
        buf = ctypes.create_string_buffer(bytes(pkt), len(pkt))
        h = MIDIHDR(lpData=ctypes.cast(buf, ctypes.c_void_p), dwBufferLength=len(pkt), dwBytesRecorded=len(pkt))
        if self.w.midiOutPrepareHeader(self.hout, ctypes.byref(h), ctypes.sizeof(h)):
            return False
        ok = self.w.midiOutLongMsg(self.hout, ctypes.byref(h), ctypes.sizeof(h)) == 0
        end = time.monotonic() + 3
        while ok and not (h.dwFlags & MHDR_DONE) and time.monotonic() < end:
            time.sleep(0.0005)
        ok = ok and bool(h.dwFlags & MHDR_DONE)
        self.w.midiOutUnprepareHeader(self.hout, ctypes.byref(h), ctypes.sizeof(h))
        return ok

    def read(self, timeout):
        try:
            return self.q.get(timeout=max(timeout, 0))
        except queue.Empty:
            return None

    def drain(self):
        while not self.q.empty():
            self.q.get_nowait()

    def close(self):
        self.closing = True
        self.requeue.put(None)
        self.w.midiInStop(self.hin)
        self.w.midiInReset(self.hin)
        for h in self.hdrs:
            self.w.midiInUnprepareHeader(self.hin, ctypes.byref(h), ctypes.sizeof(h))
        self.w.midiInClose(self.hin)
        self.w.midiOutClose(self.hout)


class WinBackend:
    def __init__(self):
        self.w = winmm()

    def _names(self, is_in):
        names, n = [], self.w.midiInGetNumDevs() if is_in else self.w.midiOutGetNumDevs()
        for i in range(n):
            caps = INCAPS() if is_in else OUTCAPS()
            get = self.w.midiInGetDevCapsW if is_in else self.w.midiOutGetDevCapsW
            names.append(caps.szPname if get(i, ctypes.byref(caps), ctypes.sizeof(caps)) == 0 else "")
        return names

    def input_names(self):
        return [n for n in self._names(True) if n]

    def output_names(self):
        return [n for n in self._names(False) if n]

    def index(self, name, is_in):
        return self._names(is_in).index(name)

    def open(self, in_name, out_name):
        return WinLink(self, in_name, out_name)


def is_elite(ident):
    return I.model_of(ident.text) == MODEL


# ---------------------------------------------------- the MIDI steps (each its own process) ---
def stage_status():
    """prints the Elite's identity; exit 0 found, 1 not (the ports that answered are listed)"""
    be = WinBackend()
    up = I.Updater(be)
    dev = up.find(is_elite)
    if dev:
        print(f"IDENT {dev.id.text}")
        dev.link.close()
        return 0
    print("MIDI inputs: " + (", ".join(be.input_names()) or "(none)"))
    return 1


def stage_check():
    """the check step only: the keyboard reads the package and restarts into our loader"""
    _, image = I.load_package(str(PACKAGE), False)
    up = I.Updater(WinBackend())
    dev = up.find(is_elite)
    if not dev:
        print("the Elite did not answer")
        return 1
    if dev.id.loader:
        dev.link.close()
        return 0
    dev.link.send(I.UPGRADE)
    time.sleep(I.DELAY["start"])

    def progress(k, end):
        if k % 20 == 0:
            print(f"  the keyboard is checking the package: {k} reads", flush=True)

    served, finished, _ = up.serve(dev.link, image, I.FINISH_CHECK, I.DELAY["idle_check"], progress)
    dev.link.close()
    print(f"  {served} reads, finished: {finished}")
    return 0 if finished else 1


def stage_key():
    """the loader running: into the chip's bootloader. Exit 0 sent, 1 the loader isn't there (yet)"""
    up = I.Updater(WinBackend())
    dev = up.find(lambda i: is_elite(i) and i.loader)
    if not dev:
        return 1
    print(f"  loader answered: {dev.id.text}")
    ok = dev.link.send(UBOOT_KEY)
    time.sleep(0.5)
    dev.link.close()
    return 0 if ok else 1


# -------------------------------------------------------------------- the run ---
class Tee:
    def __init__(self, path):
        self.f = open(path, "a", encoding="utf-8")

    def __call__(self, s=""):
        print(s, flush=True)
        self.f.write(s + "\n")
        self.f.flush()


def run_stage(say, name):
    p = subprocess.run([sys.executable, "-u", str(Path(__file__)), "--stage", name], capture_output=True, text=True)
    for ln in (p.stdout + p.stderr).splitlines():
        say("    " + ln)
    return p.returncode, p.stdout


def uboot_disks():
    ps = ("Get-CimInstance Win32_DiskDrive | Where-Object {$_.Model -match 'UBOOT'} | "
          "ForEach-Object {$_.DeviceID + '|' + $_.Model}")
    out = subprocess.run(["powershell", "-NoProfile", "-Command", ps], capture_output=True, text=True).stdout
    return [ln.strip().split("|") for ln in out.splitlines() if "|" in ln]


def stop(say, why):
    say("")
    say("STOPPED: " + why)
    say("Nothing was erased. It is safe to run this again.")
    return 1


def read_flash(say, device, path):
    env = dict(os.environ, PYTHONPATH=str(DEPS))
    if path.exists():
        path.unlink()
    p = subprocess.Popen([sys.executable, "-u", str(TOOL), "--device", device, "--chip", "wl82", f"read 0 {SIZE:#x} {path}"],
                         cwd=str(TOOL.parent), env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                         errors="replace")
    for ln in p.stdout:                                 # (errors in the log too; the progress bar only on screen)
        if "%|" in ln:
            print("\r    " + ln.rstrip()[:70], end="", flush=True)
        elif ln.strip():
            say("    " + ln.rstrip())
    return p.wait() == 0 and path.exists()


def main():
    say = Tee(LOG)
    say("")
    say("=== SMK-37 Elite backup, " + time.strftime("%Y-%m-%d %H:%M:%S") + " ===")
    if not ctypes.windll.shell32.IsUserAnAdmin():
        return stop(say, "this needs administrator rights: double-click the .bat, and say Yes to Windows")
    disks = uboot_disks()
    if not disks:
        say("Step 1 of 5: asking the keyboard who it is")
        rc, out = 1, ""
        for _ in range(10):
            rc, out = run_stage(say, "status")
            if rc == 0:
                break
            time.sleep(2)
        if rc:
            return stop(say, "no SMK-37 Elite answered. Is it plugged in and on? Close BBL Fader, and any other music "
                             "program or browser page using MIDI.")
        loader = "ota-" in out.lower()
        if not loader:
            say("Step 2 of 5: the keyboard checks the package and starts the update loader")
            rc, _ = run_stage(say, "check")
            if rc:
                return stop(say, "the check step did not finish")
        else:
            say("Step 2 of 5: already in update mode, nothing to do")
        say("Step 3 of 5: restarting into the chip's bootloader")
        sent = False
        for _ in range(20):
            time.sleep(2)
            rc, _ = run_stage(say, "key")
            if rc == 0:
                sent = True
                break
        if not sent:
            return stop(say, "the update loader did not appear. Unplug the USB cable, plug it back in, run this again.")
        say("    IF WINDOWS ASKS TO FORMAT A DISK: PRESS CANCEL. Never format it.")
        for _ in range(45):
            disks = uboot_disks()
            if disks:
                break
            time.sleep(1)
    if len(disks) != 1:
        return stop(say, f"expected exactly one WL82 UBOOT disk, found {len(disks)}. Unplug other JieLi gear, run this again.")
    device, name = disks[0]
    say(f"    found {name} at {device}")
    say("Step 4 of 5: reading the whole flash, twice (a few minutes each)")
    for i, path in enumerate((DUMP1, DUMP2), 1):
        say(f"  read {i} of 2")
        if not read_flash(say, device, path):
            return stop(say, f"read {i} failed")
    say("Step 5 of 5: checking the backup")
    a, b = DUMP1.read_bytes(), DUMP2.read_bytes()
    ha, hb = hashlib.sha256(a).hexdigest(), hashlib.sha256(b).hexdigest()
    say(f"    size {len(a)} and {len(b)} (want {SIZE})")
    say(f"    sha256 {ha}")
    say(f"    sha256 {hb}")
    say(f"    calibration mark at {TRIM_OFF:#x}: {a[TRIM_OFF:TRIM_OFF + 7]!r}")
    if len(a) != SIZE or a != b or a[TRIM_OFF:TRIM_OFF + 7] != TRIM:
        return stop(say, "the two reads don't check out: this backup can't be trusted. Run this again.")
    places = [HERE / FINAL, Path(os.environ["USERPROFILE"]) / "Documents" / "BBL-Elite-Backup" / FINAL]
    for dst in places:
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(DUMP1, dst)
        if hashlib.sha256(dst.read_bytes()).hexdigest() != ha:
            return stop(say, f"the copy at {dst} doesn't match")
        (dst.parent / (FINAL + ".sha256.txt")).write_text(ha + "  " + FINAL + "\n")
        say(f"    saved {dst}")
    say("")
    say("BACKUP GOOD. Tell Claude. Now power the keyboard off and on: it comes back in update mode, its screen may stay")
    say("dark or show an update message. That is normal until the next install.")
    say("Also copy " + FINAL + " to a USB stick or cloud drive: part of it is unique to your keyboard.")
    return 0


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--stage":
        sys.exit({"status": stage_status, "check": stage_check, "key": stage_key}[sys.argv[2]]())
    try:
        code = main()
    except Exception as e:                                  # (the window stays open: the .bat pauses)
        Tee(LOG)(f"STOPPED: {e!r}. Nothing was erased. Tell Claude: the details are in {LOG}")
        code = 1
    sys.exit(code)
