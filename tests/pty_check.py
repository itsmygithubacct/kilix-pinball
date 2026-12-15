#!/usr/bin/env python3
"""Terminal lifecycle check for kilix-pinball (run by `make test`).

For each path (Q on the title, Q twice in play, Ctrl+C followed by Q, and
SIGINT, SIGTERM, SIGHUP sent from outside) and for both frame transports
(shared memory and inline), this starts the game on a fresh pseudo-terminal
that reports a pixel size, waits until it is drawing, ends it, and checks
that the terminal settings equal the ones it started with, that the
alternate screen was left, that the keyboard and mouse modes were reset
after the last frame, and that the game printed no error.

KITTYFB_SKIP_PROBE=1 tells the SDK to assume Kitty graphics, since a bare
pseudo-terminal cannot answer the graphics probe. KITTYFB_TRANSPORT picks
the transport. Saved data goes to a temporary XDG_DATA_HOME and audio is
muted. --renderer=scalar keeps the game in the terminal even when a Wayland
session is around.

Frames sent as shared memory (t=s) wait for the terminal to read and remove
each segment, so this script plays that part: it reads each named
/dev/shm segment, checks its size and unlinks it.

Usage: pty_check.py [BINARY]   (default ../bin/kilix-pinball)
"""
import base64
import fcntl
import os
import pty
import re
import select
import signal
import struct
import sys
import tempfile
import termios
import time

HERE = os.path.dirname(os.path.abspath(__file__))
BIN = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(HERE, "..", "bin", "kilix-pinball")
LEAVE = b"\x1b[?1049l"
GRAPHICS = b"\x1b_G"
KEYBOARD_POP = re.compile(rb"\x1b\[<\d*u")
MOUSE_OFF = re.compile(rb"\x1b\[\?100[0236]l")
COMMAND = re.compile(rb"\x1b_G([^;\x1b]*);([^\x1b]*)\x1b\\")
FRAME_COMMAND = re.compile(rb"\x1b_G(?![^;\x1b]*a=d)[^;\x1b]*;[^\x1b]*\x1b\\")


class Frames:
    """Counts frames and plays the terminal's side of shared-memory transfer."""

    def __init__(self):
        self.count = 0
        self.shm = 0
        self.inline = 0
        self.bad = 0
        self.pending = b""

    def feed(self, data):
        self.pending += data
        while True:
            m = COMMAND.search(self.pending)
            if not m:
                break
            self.pending = self.pending[m.end():]
            keys = dict(kv.split(b"=", 1) for kv in m.group(1).split(b",") if b"=" in kv)
            medium = keys.get(b"t")
            if medium is None and keys.get(b"a") in (b"T", b"t") and b"m" in keys:
                # Inline chunked frame: count the first chunk of each frame.
                if b"s" in keys:
                    self.inline += 1
                    self.count += 1
                continue
            if medium != b"s":
                continue
            try:
                name = base64.b64decode(m.group(2)).decode()
            except ValueError:
                self.bad += 1
                continue
            path = "/dev/shm/" + name.lstrip("/")
            try:
                size = os.path.getsize(path)
                os.unlink(path)
            except OSError:
                continue
            need = int(keys.get(b"s", b"0")) * int(keys.get(b"v", b"0")) * 4
            if size < need:
                self.bad += 1
            self.shm += 1
            self.count += 1
        self.pending = self.pending[-(1 << 16):]


def read_for(fd, frames, seconds):
    out = bytearray()
    end = time.time() + seconds
    while time.time() < end:
        ready, _, _ = select.select([fd], [], [], 0.05)
        if ready:
            try:
                chunk = os.read(fd, 1 << 20)
            except OSError:
                break
            if not chunk:
                break
            frames.feed(chunk)
            out += chunk
    return out


def read_until(fd, frames, needle, seconds):
    out = bytearray()
    end = time.time() + seconds
    while time.time() < end and needle not in out:
        out += read_for(fd, frames, 0.1)
    return out


def close_all(*fds):
    for fd in fds:
        try:
            os.close(fd)
        except OSError:
            pass


def run(case, transport, data_home):
    frames = Frames()
    master, slave = pty.openpty()
    # 120 x 40 cells of 10 x 20 pixels: a 1200 x 800 window
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 40, 120, 1200, 800))
    before = termios.tcgetattr(slave)
    pid = os.fork()
    if pid == 0:
        os.setsid()
        os.close(master)
        fcntl.ioctl(slave, termios.TIOCSCTTY, 0)
        for fd in (0, 1, 2):
            os.dup2(slave, fd)
        if slave > 2:
            os.close(slave)
        env = {"PATH": "/usr/bin:/bin", "TERM": "xterm-kitty", "XDG_DATA_HOME": data_home,
               "HOME": data_home, "KITTYFB_SKIP_PROBE": "1", "KITTYFB_TRANSPORT": transport,
               "KILIX_PINBALL_MUTE": "1",
               "KILIX_PINBALL_DATA_DIR": os.path.join(HERE, "..", "assets")}
        os.execve(BIN, [BIN, "--renderer=scalar"], env)
    name = f"{transport} {case}"
    out = bytearray(read_until(master, frames, GRAPHICS, 15.0))
    if GRAPHICS not in out:
        os.kill(pid, signal.SIGKILL)
        os.waitpid(pid, 0)
        close_all(master, slave)
        return name, "never drew a frame"
    out += read_for(master, frames, 1.0)
    problems = []
    # The title keeps animating. Inline frames are large and slow under a
    # loaded machine, so this asks only that drawing goes on.
    idle_start = frames.count
    out += read_for(master, frames, 2.0)
    if frames.count - idle_start < 3:
        problems.append(f"only {frames.count - idle_start} frames in 2 s on the title")
    if case == "title-q":
        os.write(master, b"q")
    elif case == "game-qq":
        os.write(master, b"\r")          # Start game (first title row)
        out += read_for(master, frames, 1.0)
        os.write(master, b"q")           # asks first during a game
        out += read_for(master, frames, 0.5)
        os.write(master, b"q")           # second Q confirms
    elif case in ("ctrl-c", "layout-ctrl-c"):
        os.write(master, b"\x03" if case == "ctrl-c" else b"\x1b[1089::99;5:1u\x1b[1089::99;5:3u")
        out += read_for(master, frames, 0.5)
        if os.waitpid(pid, os.WNOHANG)[0]:
            close_all(master, slave)
            return name, "Ctrl+C closed the game"
        os.write(master, b"q")
    else:
        os.kill(pid, getattr(signal, case))
    deadline = time.time() + 10
    status = None
    while time.time() < deadline:
        out += read_for(master, frames, 0.1)
        done, status = os.waitpid(pid, os.WNOHANG)
        if done:
            break
    else:
        os.kill(pid, signal.SIGKILL)
        os.waitpid(pid, 0)
        close_all(master, slave)
        return name, "did not exit within 10 s"
    out += read_for(master, frames, 0.2)
    after = termios.tcgetattr(slave)
    close_all(master, slave)
    if frames.bad:
        problems.append(f"{frames.bad} malformed frame(s)")
    if transport == "shm" and frames.shm == 0:
        problems.append("no shared-memory frames")
    if transport == "inline" and (frames.inline == 0 or frames.shm):
        problems.append("frames did not use the inline transport")
    if after != before:
        problems.append("terminal settings not restored")
    leave_at = out.rfind(LEAVE)
    if leave_at < 0:
        problems.append("alternate screen not left")
    # Everything after the last frame (graphics commands other than deletes,
    # which the session sends while it shuts down) must reset the modes.
    last_frame = None
    for m in FRAME_COMMAND.finditer(out):
        last_frame = m
    tail = out[last_frame.end():] if last_frame else out
    if not KEYBOARD_POP.search(tail):
        problems.append("keyboard flags not popped after the last frame")
    if not MOUSE_OFF.search(tail):
        problems.append("mouse reporting not turned off after the last frame")
    if b"kilix-pinball:" in out:
        problems.append("printed an error")
    if case in ("title-q", "game-qq") and not (os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0):
        problems.append(f"exit status {status}")
    if case == "game-qq" and frames.count - idle_start < 6:
        problems.append("game did not keep drawing after Enter")
    return name, "; ".join(problems) if problems else "ok"


def main():
    if not os.access(BIN, os.X_OK):
        print(f"pty-check: {BIN} is not built", file=sys.stderr)
        return 1
    failures = 0
    with tempfile.TemporaryDirectory() as data_home:
        for transport in ("shm", "inline"):
            for case in ("title-q", "game-qq", "ctrl-c", "layout-ctrl-c", "SIGINT", "SIGTERM", "SIGHUP"):
                name, result = run(case, transport, data_home)
                ok = result == "ok"
                failures += not ok
                print(("PASS: " if ok else "FAIL: ") + f"terminal restored after {name}: {result}")
    if failures:
        print(f"pty-check: {failures} failure(s)", file=sys.stderr)
        return 1
    print("pty-check: the terminal is restored every way the game can end, both transports")
    return 0


if __name__ == "__main__":
    sys.exit(main())
