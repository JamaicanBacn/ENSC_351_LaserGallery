#!/usr/bin/env python3
"""MummyShooter's local HTTP touchscreen interface, driven by the C game."""

import argparse
import json
import select
import signal
import socket
import subprocess
import threading
import time
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parent
STAGE = ROOT.parent
HOST = "127.0.0.1"
UDP_PORT = 12345
TARGET_COUNT = 6
STAGES = {"preparing", "activating", "active", "settling", "gap", "finishing"}


def ready_state():
    return {
        "phase": "ready", "stage": "preparing", "target": 1,
        "player1": "0", "player2": "0", "target_hits": [0] * TARGET_COUNT,
        "deadline_ns": 0, "window_ms": 0, "volume": -1, "error": "",
    }


def valid_update(update):
    if not isinstance(update, dict):
        return False
    stage = update.get("stage")
    if not isinstance(stage, str) or stage not in STAGES:
        return False
    for player in ("player1", "player2"):
        value = update.get(player)
        if not isinstance(value, str) or not (1 <= len(value) <= 20 and value.isascii() and value.isdecimal()):
            return False
    for key, lower, upper in (
        ("target", 1, TARGET_COUNT), ("deadline_ns", 0, 2**64 - 1),
        ("window_ms", 0, 60000), ("volume", -1, 100),
        ("hit_targets", 0, (1 << TARGET_COUNT) - 1),
    ):
        value = update.get(key)
        if type(value) is not int or not lower <= value <= upper:
            return False
    return True


class Game:
    def __init__(self, control):
        self.control = control
        self.lock = threading.Lock()
        self.state = ready_state()
        self.process = None
        self.peer = None
        self.ending = False
        self.return_to_menu = False
        self.closing = False

    def snapshot(self):
        with self.lock:
            return self._snapshot()

    def _snapshot(self):
        deadline = self.state["deadline_ns"]
        remaining = max(0, (deadline - time.monotonic_ns() + 999_999) // 1_000_000)
        remaining = min(remaining, self.state["window_ms"])
        return {
            **self.state, "remaining_ms": remaining, "ending": self.ending,
        }

    def action(self, action):
        with self.lock:
            if action == "start" and self.process is None and not self.closing:
                self.state = ready_state()
                try:
                    self.process = subprocess.Popen(
                        [STAGE / "ENSC351_GALLERY", "--play"],
                        cwd=STAGE, start_new_session=True,
                    )
                    self.state["phase"] = "playing"
                except OSError as error:
                    self.state["error"] = f"Could not start the game: {error.strerror}."
            elif action in ("end", "reset") and self.process is not None:
                self.ending = True
                self.return_to_menu |= action == "reset"
            elif action == "reset":
                self.state = ready_state()
            return self._snapshot()

    def _receive_updates(self):
        # Bound the drain so control requests can acquire the lock even during a burst.
        for _ in range(32):
            try:
                packet, peer = self.control.recvfrom(1024)
            except BlockingIOError:
                break
            if self.process is None or (self.peer is not None and self.peer != peer):
                continue
            try:
                update = json.loads(packet)
            except ValueError:
                continue
            if not valid_update(update) or update.get("pid") != self.process.pid:
                continue
            self.peer = peer
            for key in (
                "stage", "target", "deadline_ns", "window_ms", "player1",
                "player2", "volume",
            ):
                self.state[key] = update[key]
            self.state["target_hits"] = [
                (update["hit_targets"] >> i) & 1 for i in range(TARGET_COUNT)
            ]

    def monitor(self, done):
        while not done.is_set():
            select.select([self.control], [], [], 0.1)
            with self.lock:
                self._receive_updates()
                if self.process is None:
                    continue
                result = self.process.poll()
                if result is not None:
                    # The last datagram is already queued once its sender has exited.
                    self._receive_updates()
                    if self.return_to_menu and result == 0:
                        self.state = ready_state()
                    else:
                        self.state.update(phase="finished", deadline_ns=0, window_ms=0)
                        if result != 0:
                            self.state["error"] = f"Game exited with status {result}. Check the Beagle terminal."
                    self.process = self.peer = None
                    self.ending = self.return_to_menu = False
                elif self.ending and self.peer is not None:
                    try:
                        self.control.sendto(b"end", self.peer)
                    except BlockingIOError:
                        pass

    def close(self):
        with self.lock:
            self.closing = self.ending = True
            child = self.process
        if child is not None:
            # The round closes its servo and releases hardware before the kiosk exits.
            child.wait()


def handler_for(game, origin):
    class Handler(SimpleHTTPRequestHandler):
        def __init__(self, *args, **kwargs):
            super().__init__(*args, directory=str(ROOT / "ui"), **kwargs)

        def log_request(self, code="-", size="-"):
            if self.path != "/api/state" or code != 200:
                super().log_request(code, size)

        def send_json(self, data, status=200):
            body = json.dumps(data).encode()
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.path == "/api/state":
                self.send_json(game.snapshot())
            else:
                super().do_GET()

        def do_POST(self):
            if self.headers.get("Origin") not in (None, origin):
                self.send_json({"error": "Origin not allowed"}, 403)
                return
            if self.path not in ("/api/start", "/api/reset", "/api/end"):
                self.send_json({"error": "Unknown action"}, 404)
                return
            self.send_json(game.action(self.path.removeprefix("/api/")))

    return Handler


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", type=int, default=8080)
    args = parser.parse_args()
    origin = f"http://{HOST}:{args.port}"

    shutting_down = False

    def terminate(_signal, _frame):
        nonlocal shutting_down
        if not shutting_down:
            shutting_down = True
            raise KeyboardInterrupt

    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as control:
        control.bind((HOST, UDP_PORT))
        control.setblocking(False)
        game = Game(control)
        with ThreadingHTTPServer((HOST, args.port), handler_for(game, origin)) as server:
            done = threading.Event()
            monitor = threading.Thread(target=game.monitor, args=(done,))
            monitor.start()
            signal.signal(signal.SIGINT, terminate)
            signal.signal(signal.SIGTERM, terminate)
            print(f"Mummy Shootout ready at {origin}", flush=True)
            try:
                server.serve_forever()
            except KeyboardInterrupt:
                pass
            finally:
                shutting_down = True
                try:
                    game.close()
                finally:
                    done.set()
                    monitor.join()


if __name__ == "__main__":
    main()
