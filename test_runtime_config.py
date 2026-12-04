"""
GPS UART Monitor - Runtime Configuration Tests
CR-03: Command-line arguments and UART configuration
"""

import os
import pty
import signal
import subprocess
import termios
import time


EXECUTABLE = "./gps_monitor"


def test_cli(name, arguments, expected, expected_code):
    """Validate command-line output and exit status."""
    result = subprocess.run(
        [EXECUTABLE, *arguments],
        capture_output=True,
        text=True,
        timeout=5,
    )

    output = result.stdout + result.stderr

    return (
        result.returncode == expected_code
        and expected in output
    )


def test_runtime():
    """Validate UART device, baud rate and timeout."""
    master_fd, slave_fd = pty.openpty()
    device = os.ttyname(slave_fd)
    process = None

    try:
        start = time.monotonic()

        process = subprocess.Popen(
            [
                EXECUTABLE,
                "-d", device,
                "-b", "115200",
                "-t", "2",
            ],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )

        time.sleep(0.5)

        attributes = termios.tcgetattr(slave_fd)

        baud_ok = (
            process.poll() is None
            and attributes[4] == termios.B115200
            and attributes[5] == termios.B115200
        )

        time.sleep(2.5)

        if process.poll() is None:
            process.send_signal(signal.SIGINT)

        output, _ = process.communicate(timeout=5)
        elapsed = time.monotonic() - start

        device_ok = (
            f"Reading from {device}" in output
            and process.returncode == 0
        )

        timeout_ok = (
            "GPS WARNING: No new GPS data received!" in output
            and elapsed < 5
            and process.returncode == 0
        )

        return [
            ("Runtime UART device", device_ok),
            ("Runtime baud rate - 115200", baud_ok),
            ("Runtime timeout - 2 seconds", timeout_ok),
        ]

    finally:
        if process is not None and process.poll() is None:
            process.kill()
            process.communicate()

        os.close(master_fd)
        os.close(slave_fd)


def main():
    print("\nGPS UART Monitor - CR-03 Tests")
    print("=" * 45)

    cases = [
        ("Help message", ["-h"], "Usage:", 0),

        ("Unsupported baud rate",
         ["-b", "12345"],
         "Unsupported baud rate", 1),

        ("Negative timeout",
         ["-t", "-5"],
         "Invalid timeout", 1),

        ("Non-numeric timeout",
         ["-t", "abc"],
         "Invalid timeout", 1),

        ("Zero timeout",
         ["-t", "0"],
         "Invalid timeout", 1),

        ("Unexpected argument",
         ["-t", "5", "abc"],
         "Unexpected argument", 1),

        ("Unknown option",
         ["-x"],
         "invalid option", 1),

        ("Missing option value",
         ["-d"],
         "option requires an argument", 1),
    ]

    results = []

    for name, arguments, expected, code in cases:
        passed = test_cli(
            name, arguments, expected, code
        )
        results.append((name, passed))

    results.extend(test_runtime())

    for name, passed in results:
        print(f"[{'PASS' if passed else 'FAIL'}] {name}")

    passed_count = sum(passed for _, passed in results)

    print("=" * 45)
    print(f"Results: {passed_count}/{len(results)} passed")

    return 0 if passed_count == len(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())