#!/usr/bin/env python3

"""Replay synthetic NMEA data through a virtual UART."""

import os
import pty
import signal
import subprocess
import time
from pathlib import Path


PROJECT_DIR = Path(__file__).resolve().parent
LOG_FILE = PROJECT_DIR / "test_data" / "sample_nmea.log"
EXECUTABLE = PROJECT_DIR / "gps_monitor"

MESSAGE_INTERVAL = 1.0


def main():
    if not EXECUTABLE.is_file():
        print("GPS Monitor executable not found. Run make first.")
        return 1

    if not LOG_FILE.is_file():
        print("Sample NMEA log not found.")
        return 1

    master_fd, slave_fd = pty.openpty()
    device = os.ttyname(slave_fd)

    process = None

    try:
        print(f"Virtual UART: {device}", flush=True)
        print(f"Replaying: {LOG_FILE.name}", flush=True)

        process = subprocess.Popen(
            [str(EXECUTABLE), "-d", device]
        )

        time.sleep(1)

        with LOG_FILE.open("rb") as log:
            for sentence in log:
                if process.poll() is not None:
                    break

                os.write(master_fd, sentence)
                time.sleep(MESSAGE_INTERVAL)

        if process.poll() is None:
            process.send_signal(signal.SIGINT)

        return process.wait(timeout=5)

    except KeyboardInterrupt:
        return 130

    finally:
        if process is not None and process.poll() is None:
            process.send_signal(signal.SIGINT)

            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()

        os.close(master_fd)
        os.close(slave_fd)


if __name__ == "__main__":
    raise SystemExit(main())