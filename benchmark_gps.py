"""
GPS UART Monitor - Performance Benchmark
CR-02: Byte-by-byte vs buffered UART reading
"""

import os
import pty
import re
import signal
import subprocess
import tempfile
import time
from pathlib import Path

from test_gps import nmea_sentence


MESSAGE_COUNT = 100

PROJECT_DIR = Path(__file__).resolve().parent

OLD_SOURCE = PROJECT_DIR / "benchmarks" / "gps_monitor_CR01.c"

NEW_SOURCES = [
    PROJECT_DIR / "main.c",
    PROJECT_DIR / "uart.c",
    PROJECT_DIR / "nmea.c",
    PROJECT_DIR / "display.c",
]

GPS_MESSAGE = (
    "GPGGA,123519,4807.038,N,01131.000,E,"
    "1,08,0.9,545.4,M,46.9,M,,"
)


def benchmark(sources, name, runtime_config=False):
    """Measure UART system calls for one version."""

    master_fd, slave_fd = pty.openpty()
    device = os.ttyname(slave_fd)
    process = None

    try:
        with tempfile.TemporaryDirectory() as temp_dir:
            executable = Path(temp_dir) / "gps_benchmark"
            trace_file = Path(temp_dir) / "trace.txt"
            output_file = Path(temp_dir) / "output.txt"

            subprocess.run(
                [
                    "gcc",
                    "-Wall",
                    "-Wextra",
                    "-Wpedantic",
                    "-Werror",
                    *([f'-DGPS_DEVICE="{device}"'] if not runtime_config else []),
                    *[str(source) for source in sources],
                    "-o",
                    str(executable),
                ],
                check=True,
            )

            with output_file.open("w") as output:
                process = subprocess.Popen(
                    [
                        "strace",
                        "-yy",
                        "-e", "trace=read,poll",
                        "-o", str(trace_file),
                        str(executable),
                        *(["-d", device] if runtime_config else []),
                    ],
                    stdout=output,
                    stderr=subprocess.STDOUT,
                    start_new_session=True,
                )

                time.sleep(1)

                data = nmea_sentence(GPS_MESSAGE)

                for _ in range(MESSAGE_COUNT):
                    if process.poll() is not None:
                        raise RuntimeError("GPS monitor stopped")

                    written = os.write(master_fd, data)

                    if written != len(data):
                        raise RuntimeError("Incomplete UART write")

                    time.sleep(0.02)

                deadline = time.monotonic() + 15

                while time.monotonic() < deadline:
                    if output_file.read_text().count(
                        "FIX OK"
                    ) >= MESSAGE_COUNT:
                        break

                    if process.poll() is not None:
                        break

                    time.sleep(0.1)

                if process.poll() is None:
                    os.killpg(process.pid, signal.SIGINT)

                process.wait(timeout=5)

            trace = trace_file.read_text()
            output = output_file.read_text()

            uart_reads = [
                line for line in trace.splitlines()
                if line.startswith("read(")
                and f"<{device}" in line
            ]

            poll_calls = [
                line for line in trace.splitlines()
                if line.startswith("poll(")
            ]

            total_bytes = 0

            for line in uart_reads:
                match = re.search(r"=\s+(\d+)\s*$", line)

                if match:
                    total_bytes += int(match.group(1))

            processed = output.count("FIX OK")

            print(f"\n{name}")
            print("-" * 45)
            print(f"UART read() calls : {len(uart_reads)}")
            print(f"poll() calls      : {len(poll_calls)}")
            print(f"Bytes received    : {total_bytes}")
            print(f"Messages processed: {processed}")

            expected_bytes = len(data) * MESSAGE_COUNT

            if (
                processed != MESSAGE_COUNT
                or total_bytes != expected_bytes
                or process.returncode != 0
            ):
                raise RuntimeError(
                    "Benchmark validation failed"
                )

            return len(uart_reads), len(poll_calls)

    finally:
        if process is not None and process.poll() is None:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()

        os.close(master_fd)
        os.close(slave_fd)


def main():
    print("GPS UART Monitor - CR-02 Benchmark")
    print("=" * 45)
    print(f"Messages per version: {MESSAGE_COUNT}")

    old_reads, old_polls = benchmark(
        [OLD_SOURCE],
        "CR-01: Byte-by-byte reading",
    )

    new_reads, new_polls = benchmark(
        NEW_SOURCES,
        "CR-13: Modular buffered reading",
        runtime_config=True,
    )

    read_reduction = (
        (old_reads - new_reads) / old_reads * 100
    )

    poll_reduction = (
        (old_polls - new_polls) / old_polls * 100
    )

    print("\nPerformance comparison")
    print("=" * 45)
    print(f"read() reduction: {read_reduction:.2f}%")
    print(f"poll() reduction: {poll_reduction:.2f}%")
    print("Benchmark completed successfully.")


if __name__ == "__main__":
    main()