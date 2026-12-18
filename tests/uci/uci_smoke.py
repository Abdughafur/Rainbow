#!/usr/bin/env python3
"""UCI integration smoke test for Rainbow.

Usage: python tests/uci/uci_smoke.py <path-to-rainbow-executable>
"""

import os
import queue
import subprocess
import sys
import threading
import time


class Engine:
    def __init__(self, path):
        self.proc = subprocess.Popen(
            [path],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            bufsize=1,
        )
        self.lines = queue.Queue()
        self.all_lines = []
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()

    def _read(self):
        for line in self.proc.stdout:
            line = line.rstrip("\r\n")
            self.all_lines.append(line)
            self.lines.put(line)

    def send(self, text):
        self.proc.stdin.write(text + "\n")
        self.proc.stdin.flush()

    def wait_for(self, predicate, timeout=30.0, description="line"):
        deadline = time.time() + timeout
        while time.time() < deadline:
            try:
                line = self.lines.get(timeout=0.1)
            except queue.Empty:
                if self.proc.poll() is not None and self.lines.empty():
                    raise AssertionError(f"engine exited while waiting for {description}")
                continue
            if predicate(line):
                return line
        raise AssertionError(f"timeout waiting for {description}")

    def expect_prefix(self, prefix, timeout=30.0):
        return self.wait_for(lambda l: l.startswith(prefix), timeout, prefix)

    def drain_until_bestmove(self, timeout=30.0):
        infos = []

        def check(line):
            if line.startswith("info "):
                infos.append(line)
            if line.startswith("bestmove "):
                return True
            if line.startswith("readyok") or line.startswith("info string"):
                return False
            return False

        best = self.wait_for(check, timeout, "bestmove")
        return infos, best

    def close(self):
        try:
            self.send("quit")
            self.proc.wait(timeout=10)
        except Exception:
            self.proc.kill()
        if self.proc.returncode not in (0, None):
            raise AssertionError(f"engine exited with code {self.proc.returncode}")


def check(condition, message):
    if not condition:
        raise AssertionError(message)


def main():
    if len(sys.argv) != 2:
        print("usage: uci_smoke.py <engine>")
        return 2
    engine = Engine(os.path.abspath(sys.argv[1]))
    try:
        engine.send("uci")
        engine.expect_prefix("id name Rainbow")
        engine.expect_prefix("id author")
        seen = []
        while True:
            line = engine.wait_for(lambda l: True, 10, "uci options")
            seen.append(line)
            if line == "uciok":
                break
        option_lines = [l for l in seen if l.startswith("option name ")]
        for name in ["Hash", "Threads", "Clear Hash", "MultiPV", "Ponder", "EvalFile"]:
            check(any(l.startswith(f"option name {name} ") for l in option_lines),
                  f"missing UCI option {name}")

        engine.send("isready")
        engine.expect_prefix("readyok")

        engine.send("setoption name Hash value 16")
        engine.send("setoption name Threads value 2")
        engine.send("setoption name MultiPV value 3")
        engine.send("setoption name Ponder value true")
        engine.send("setoption name Clear Hash")
        engine.send("ucinewgame")
        engine.send("isready")
        engine.expect_prefix("readyok")

        # Fixed-depth search with MultiPV and Lazy SMP.
        engine.send("position startpos moves e2e4 e7e5 g1f3")
        engine.send("go depth 5")
        infos, best = engine.drain_until_bestmove(timeout=60)
        check(len(infos) > 0, "no info lines emitted")
        check(any("score cp" in l or "score mate" in l for l in infos), "no score in info")
        check(any(" pv " in l for l in infos), "no principal variation in info")
        check(any("multipv 1" in l for l in infos), "MultiPV 1 line missing")
        check(any("multipv 3" in l for l in infos), "MultiPV 3 line missing")
        check("nodes" in infos[-1] and "nps" in infos[-1] and "time" in infos[-1], "info fields missing")
        move = best.split()[1]
        check(move != "0000" and len(move) in (4, 5), f"bad bestmove {best}")

        # Infinite search: isready must answer during search, stop must end it.
        engine.send("setoption name MultiPV value 1")
        engine.send("position startpos")
        engine.send("go infinite")
        engine.wait_for(lambda l: l.startswith("info depth"), 15, "first info line")
        engine.send("isready")
        engine.expect_prefix("readyok", 5)
        engine.send("stop")
        _, best = engine.drain_until_bestmove(timeout=15)
        check(best.split()[1] != "0000", "infinite search returned no move")

        # Stop sent immediately after go must still produce a bestmove.
        engine.send("position startpos")
        engine.send("go infinite")
        engine.send("stop")
        _, best = engine.drain_until_bestmove(timeout=10)
        check(best.split()[1] != "0000", "immediate stop returned no move")

        # Node limit.
        engine.send("position startpos")
        engine.send("go nodes 5000")
        _, best = engine.drain_until_bestmove(timeout=20)
        check(best.split()[1] != "0000", "node-limited search returned no move")

        # Clock-based search.
        engine.send("position startpos")
        engine.send("go wtime 1000 btime 1000 winc 10 binc 10")
        _, best = engine.drain_until_bestmove(timeout=10)
        check(best.split()[1] != "0000", "timed search returned no move")

        # Ponder, then ponderhit.
        engine.send("position startpos moves d2d4")
        engine.send("go ponder wtime 2000 btime 2000 winc 50 binc 50")
        engine.wait_for(lambda l: l.startswith("info depth"), 15, "pondering info line")
        engine.send("ponderhit")
        _, best = engine.drain_until_bestmove(timeout=10)
        check(best.split()[1] != "0000", "pondering search returned no move")

        # Mate in one from a FEN.
        engine.send("position fen 6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1")
        engine.send("go depth 4")
        infos, best = engine.drain_until_bestmove(timeout=30)
        check(best.split()[1] == "a1a8", f"expected mate move a1a8, got {best}")
        check(any("score mate 1" in l for l in infos), "mate score missing")

        # Invalid position must not crash or produce a bogus move.
        engine.send("position fen not a fen")
        engine.send("isready")
        engine.expect_prefix("readyok")

        # Protocol hygiene: every stdout line must be a known UCI line.
        allowed = ("id ", "option ", "uciok", "readyok", "info ", "bestmove ")
        for line in engine.all_lines:
            check(line.startswith(allowed), f"non-UCI output line: {line!r}")

        engine.close()
        print("PASS: UCI smoke test")
        return 0
    except Exception:
        try:
            engine.proc.kill()
        except Exception:
            pass
        raise


if __name__ == "__main__":
    try:
        sys.exit(main())
    except AssertionError as exc:
        print(f"FAIL: {exc}")
        sys.exit(1)
