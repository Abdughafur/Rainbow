#!/usr/bin/env python3
"""Rainbow match / self-play runner.

Plays repeated UCI games between two engines with the same time or node limit,
balanced openings and swapped colours. Writes a PGN file and a statistical
summary with an estimated Elo difference and confidence interval.

The chess rules and PGN writer use python-chess. Rainbow itself has no Python
dependency; this is test tooling only:

    pip install python-chess

Examples:
    python match/run_match.py --engine-a build/bin/rainbow.exe \\
        --engine-b build/bin/rainbow.exe --games 6 --movetime 100 \\
        --pgn match/pgn/rainbow-selfplay.pgn

    python match/run_match.py --engine-a build/bin/rainbow.exe \\
        --engine-b /path/to/stockfish --games 20 --movetime 1000 \\
        --pgn match/pgn/rainbow-vs-stockfish.pgn
"""

import argparse
import datetime as dt
import math
import os
import queue
import shlex
import subprocess
import sys
import threading
import time

try:
    import chess
    import chess.pgn
except ImportError:
    print("ERROR: python-chess is required for match testing: pip install python-chess", file=sys.stderr)
    sys.exit(2)


# A small set of diverse, legal openings. Each line is a sequence of UCI moves
# from the standard starting position. Colours are swapped for each pairing.
OPENINGS = [
    [],
    ["e2e4", "e7e5", "g1f3", "b8c6", "f1b5", "a7a6"],
    ["e2e4", "c7c5", "g1f3", "d7d6", "d2d4", "c5d4"],
    ["d2d4", "d7d5", "c2c4", "e7e6", "b1c3", "g8f6"],
    ["d2d4", "g8f6", "c2c4", "g7g6", "b1c3", "f8g7"],
    ["c2c4", "e7e5", "b1c3", "g8f6", "g2g3", "d7d5"],
    ["g1f3", "d7d5", "g2g3", "g8f6", "f1g2", "g7g6"],
    ["e2e4", "e7e6", "d2d4", "d7d5", "b1c3", "g8f6"],
]


class UCIEngine:
    def __init__(self, command, name, log_path=None):
        self.command = command
        self.name = name
        self.log_path = log_path
        self.proc = subprocess.Popen(
            command,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            bufsize=1,
            cwd=os.getcwd(),
        )
        self.lines = queue.Queue()
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()
        self.log = open(log_path, "a", encoding="utf-8") if log_path else None
        self.send("uci")
        self.wait_for(lambda l: l == "uciok", 30.0)
        self.send("isready")
        self.wait_for(lambda l: l == "readyok", 30.0)
        self.send("ucinewgame")
        self.send("isready")
        self.wait_for(lambda l: l == "readyok", 30.0)

    def _read(self):
        for raw in self.proc.stdout:
            line = raw.rstrip("\r\n")
            if self.log is not None:
                self.log.write(f"< {line}\n")
                self.log.flush()
            self.lines.put(line)

    def send(self, text):
        if self.log is not None:
            self.log.write(f"> {text}\n")
            self.log.flush()
        try:
            self.proc.stdin.write(text + "\n")
            self.proc.stdin.flush()
        except (BrokenPipeError, OSError):
            pass

    def wait_for(self, predicate, timeout, description="line"):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            try:
                line = self.lines.get(timeout=0.05)
            except queue.Empty:
                if self.proc.poll() is not None and self.lines.empty():
                    raise RuntimeError(f"{self.name} exited while waiting for {description}")
                continue
            if predicate(line):
                return line
        raise RuntimeError(f"{self.name}: timeout waiting for {description}")

    def bestmove(self, board, limit_args, timeout):
        self.send("position startpos moves " + " ".join(m.uci() for m in board.move_stack))
        self.send("go " + " ".join(limit_args))
        line = self.wait_for(lambda l: l.startswith("bestmove "), timeout, "bestmove")
        return line.split()[1]

    def new_game(self):
        self.send("ucinewgame")
        self.send("isready")
        self.wait_for(lambda l: l == "readyok", 30.0)

    def close(self):
        try:
            self.send("quit")
            self.proc.wait(timeout=10)
        except Exception:
            try:
                self.proc.kill()
            except Exception:
                pass
        finally:
            if self.log is not None:
                self.log.close()


def elo_from_score(score):
    if score <= 0.0:
        return -math.inf
    if score >= 1.0:
        return math.inf
    return -400.0 * math.log10(1.0 / score - 1.0)


def score_interval(wins, draws, losses, z=1.959963984540054):
    """Normal-approximation 95% interval for the score and for Elo.

    The variance accounts for drawing probability; it is an approximate
    interval, not an exact confidence statement. With few games it is wide.
    """
    games = wins + draws + losses
    if games == 0:
        return (0.0, 0.0, 0.0, 0.0)
    score = (wins + 0.5 * draws) / games
    # Var(score) for one game = pW + pD/4 - score^2.
    variance = max(0.0, (wins + 0.25 * draws) / games - score * score)
    se = math.sqrt(variance / games) if games > 0 else 0.0
    lo = max(0.0, score - z * se)
    hi = min(1.0, score + z * se)
    return score, lo, hi, se


def parse_engine_command(text):
    parts = shlex.split(text, posix=False)
    cleaned = []
    for part in parts:
        if len(part) >= 2 and part[0] == part[-1] and part[0] in ("\"", "'"):
            part = part[1:-1]
        cleaned.append(part)
    if cleaned and os.path.exists(cleaned[0]):
        cleaned[0] = os.path.abspath(cleaned[0])
    return cleaned


def main():
    parser = argparse.ArgumentParser(description="Run balanced UCI engine matches.")
    parser.add_argument("--engine-a", required=True, help="Path/command for engine A")
    parser.add_argument("--engine-b", required=True, help="Path/command for engine B")
    parser.add_argument("--name-a", default="Rainbow-A")
    parser.add_argument("--name-b", default="Rainbow-B")
    parser.add_argument("--games", type=int, default=10, help="Total games (even, colour balanced)")
    parser.add_argument("--movetime", type=int, default=100, help="Milliseconds per move")
    parser.add_argument("--nodes", type=int, default=0, help="Use fixed nodes instead of movetime")
    parser.add_argument("--pgn", default="match/pgn/match.pgn")
    parser.add_argument("--summary", default="", help="Summary path (default: beside PGN)")
    parser.add_argument("--log-dir", default="", help="Directory for per-engine UCI logs")
    parser.add_argument("--max-plies", type=int, default=300)
    parser.add_argument("--timeout", type=float, default=120.0, help="Seconds per move wait")
    parser.add_argument("--seed", type=int, default=1)
    args = parser.parse_args()

    if args.games <= 0:
        print("ERROR: --games must be positive", file=sys.stderr)
        return 2
    if args.nodes <= 0 and args.movetime <= 0:
        print("ERROR: --movetime must be positive", file=sys.stderr)
        return 2
    if args.games % 2 != 0:
        print("WARNING: an odd game count leaves colours slightly unbalanced", file=sys.stderr)

    os.makedirs(os.path.dirname(os.path.abspath(args.pgn)), exist_ok=True)
    summary_path = args.summary or os.path.splitext(args.pgn)[0] + ".summary.txt"
    os.makedirs(os.path.dirname(os.path.abspath(summary_path)), exist_ok=True)
    log_a = log_b = None
    if args.log_dir:
        os.makedirs(args.log_dir, exist_ok=True)
        stamp = dt.datetime.now().strftime("%Y%m%d-%H%M%S")
        log_a = os.path.join(args.log_dir, f"engine-a-{stamp}.log")
        log_b = os.path.join(args.log_dir, f"engine-b-{stamp}.log")

    engine_a = UCIEngine(parse_engine_command(args.engine_a), args.name_a, log_a)
    engine_b = UCIEngine(parse_engine_command(args.engine_b), args.name_b, log_b)
    limit_args = [f"nodes {args.nodes}"] if args.nodes > 0 else [f"movetime {args.movetime}"]

    pgn_path = args.pgn
    with open(pgn_path, "w", encoding="utf-8") as pgn_file:
        # Generate games with swapped colours for each opening pair.
        results = []
        start = time.monotonic()
        total_games = args.games
        opening_index = 0
        for game_number in range(total_games):
            opening = OPENINGS[opening_index % len(OPENINGS)]
            if game_number % 2 == 1:
                # Next game of this opening: swap colours and pair again.
                opening_index += 1
            a_is_white = (game_number % 2 == 0)
            board = chess.Board()
            for move_uci in opening:
                move = chess.Move.from_uci(move_uci)
                if move not in board.legal_moves:
                    raise RuntimeError(f"Open book move is illegal: {move_uci}")
                board.push(move)

            engine_a.new_game()
            engine_b.new_game()

            # First move after the opening is played by the side to move. If
            # the opening is empty, white moves first.
            for _ply in range(args.max_plies):
                if board.is_game_over(claim_draw=True):
                    break
                engine = engine_a if ((board.turn == chess.WHITE) == a_is_white) else engine_b
                try:
                    best = engine.bestmove(board, limit_args, args.timeout)
                except RuntimeError as exc:
                    print(f"ERROR game {game_number + 1}: {exc}", file=sys.stderr)
                    board = None
                    break
                if best == "0000":
                    break
                try:
                    move = chess.Move.from_uci(best)
                except ValueError:
                    print(f"ERROR game {game_number + 1}: illegal move text {best!r}", file=sys.stderr)
                    board = None
                    break
                if move not in board.legal_moves:
                    print(f"ERROR game {game_number + 1}: illegal move {best} in {board.fen()}", file=sys.stderr)
                    board = None
                    break
                board.push(move)

            if board is None:
                engine_a.close()
                engine_b.close()
                return 1

            if board.is_game_over(claim_draw=True):
                outcome = board.outcome(claim_draw=True)
                result = outcome.result() if outcome else "*"
                reason = outcome.termination.name if outcome else "UNKNOWN"
            else:
                result = "*"
                reason = "MAX_PLIES"

            if a_is_white:
                white_name, black_name = args.name_a, args.name_b
                a_result = result
            else:
                white_name, black_name = args.name_b, args.name_a
                a_result = {"1-0": "0-1", "0-1": "1-0", "1/2-1/2": "1/2-1/2", "*": "*"}[result]

            if a_result == "1-0":
                a_score = 1.0
            elif a_result == "0-1":
                a_score = 0.0
            elif a_result == "1/2-1/2":
                a_score = 0.5
            else:
                a_score = -1.0

            # Emit a complete PGN game for this round.
            game = chess.pgn.Game()
            game.headers["Event"] = "Rainbow match"
            game.headers["Site"] = "Local"
            game.headers["Date"] = dt.date.today().strftime("%Y.%m.%d")
            game.headers["Round"] = str(game_number + 1)
            game.headers["White"] = white_name
            game.headers["Black"] = black_name
            game.headers["Result"] = result
            game.headers["Termination"] = reason
            game.headers["TimeControl"] = f"nodes {args.nodes}" if args.nodes > 0 else f"movetime {args.movetime}"
            node = game
            for move in board.move_stack:
                node = node.add_variation(move)
            pgn_file.write(str(game) + "\n\n")
            pgn_file.flush()

            results.append((result, reason, a_score))
            print(
                f"game {game_number + 1}/{total_games}: {white_name} vs {black_name} -> {result} ({reason})"
            )

        wins = sum(1 for r, _, s in results if s == 1.0)
        draws = sum(1 for r, _, s in results if s == 0.5)
        losses = sum(1 for r, _, s in results if s == 0.0)
        unplayed = sum(1 for r, _, s in results if s < 0.0)
        played = wins + draws + losses
        score, lo, hi, se = score_interval(wins, draws, losses)
        elo = elo_from_score(score) if played > 0 else 0.0
        elo_lo = elo_from_score(lo) if played > 0 and lo > 0 else -math.inf
        elo_hi = elo_from_score(hi) if played > 0 and hi < 1 else math.inf
        elapsed = time.monotonic() - start

        def fmt_elo(x):
            if math.isinf(x):
                return "-inf" if x < 0 else "+inf"
            return f"{x:+.1f}"

        lines = [
            "Rainbow match summary",
            f"engine A: {args.name_a} ({args.engine_a})",
            f"engine B: {args.name_b} ({args.engine_b})",
            f"time control: {'nodes ' + str(args.nodes) if args.nodes > 0 else 'movetime ' + str(args.movetime) + ' ms'}",
            f"games: {played} played, {unplayed} without result",
            f"W-D-L for engine A: {wins}-{draws}-{losses}",
            f"score: {score * 100.0:.2f}% ({score:.4f})",
            f"95% score interval (normal approx): {lo * 100.0:.2f}% .. {hi * 100.0:.2f}%",
            f"estimated Elo difference A-B: {fmt_elo(elo)} (95% interval {fmt_elo(elo_lo)} .. {fmt_elo(elo_hi)})",
            f"elapsed: {elapsed:.1f} s",
            f"PGN: {pgn_path}",
            "Note: the Elo interval is approximate and wide for small game counts.",
        ]
        text = "\n".join(lines) + "\n"
        with open(summary_path, "w", encoding="utf-8") as summary_file:
            summary_file.write(text)
        print("\n" + text)
        if log_a:
            print(f"UCI log A: {log_a}")
        if log_b:
            print(f"UCI log B: {log_b}")

    engine_a.close()
    engine_b.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
