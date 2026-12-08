import csv
import socket
import time
from pathlib import Path

address = ("127.0.0.1", 5005)
root = Path(__file__).resolve().parent.parent
csv_path = root / "MiniGameRuntime" / "assets" / "pose_samples.csv"

with csv_path.open(encoding="utf-8-sig", newline="") as file:
    reader = csv.reader(file)
    if next(reader, None) != ["t_ms", "wrist_x", "valid"]:
        raise ValueError("Unexpected pose_samples.csv header")
    samples = list(reader)

if not samples:
    raise ValueError("pose_samples.csv contains no samples")

with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender:
    start = time.monotonic()

    for t_ms, wrist_x, valid in samples:
        wait_seconds = start + int(t_ms) / 1000.0 - time.monotonic()
        if wait_seconds > 0:
            time.sleep(wait_seconds)

        message = f"{t_ms},{wrist_x},{valid}"
        sender.sendto(message.encode("utf-8"), address)
        print(f"[Send] {message}", flush=True)