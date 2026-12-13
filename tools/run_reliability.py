"""Run six local UDP experiments with the compiled Windows client and server."""
import csv
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MODES = ("baseline", "loss_5", "loss_10", "loss_20",
         "delay_100_loss_5", "jitter_loss_10")


def run_mode(mode, folder):
    output = folder / (mode + ".csv")
    log = folder / (mode + ".log")
    with log.open("wb") as stream:
        server = subprocess.Popen([ROOT / "server/server.exe", mode], cwd=ROOT,
                                  stdout=stream, stderr=subprocess.STDOUT,
                                  creationflags=subprocess.CREATE_NO_WINDOW)
        try:
            deadline = time.monotonic() + 10
            while b"Waiting for PING or SHOOT" not in log.read_bytes():
                if server.poll() is not None or time.monotonic() >= deadline:
                    raise RuntimeError(f"Cannot start {mode}: {log.read_text(errors='replace')}")
                time.sleep(0.05)
            run = subprocess.run([ROOT / "client/client.exe", "--series", mode, output],
                                 cwd=ROOT, check=True, capture_output=True, text=True, timeout=850)
        finally:
            if server.poll() is None:
                server.terminate()
            server.wait(5)
    print(run.stdout.splitlines()[-1], flush=True)
    with output.open(newline="") as source:
        rows = list(csv.DictReader(source, delimiter=";"))
    if [int(r["sequence"]) for r in rows] != list(range(1, 51)):
        raise ValueError(f"Incomplete sequence list: {mode}")
    if any(r["experiment_id"] != mode or r["status"] not in ("confirmed", "failed")
           or not 1 <= int(r["attempts"]) <= 5 for r in rows):
        raise ValueError(f"Invalid delivery record: {mode}")
    return rows


def main():
    output = ROOT / (sys.argv[1] if len(sys.argv) > 1 else "docs/reliability_samples.csv")
    if output.exists():
        raise SystemExit(f"Already exists: {output}. Supply a fresh output filename.")
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        folder = Path(tmp)
        rows = []
        for mode in MODES:
            rows.extend(run_mode(mode, folder))
        merged = folder / "merged.csv"
        with merged.open("w", newline="", encoding="utf-8") as stream:
            writer = csv.DictWriter(stream, fieldnames=list(rows[0]), delimiter=";")
            writer.writeheader()
            writer.writerows(rows)
        os.rename(merged, output)  # On Windows this refuses an existing destination.
    print(f"Saved {len(rows)} commands to {output}")


if __name__ == "__main__":
    main()
