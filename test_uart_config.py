import os
import pty
import signal
import subprocess
import tempfile
import termios
import time
from pathlib import Path


def test_uart_restore(executable, stop_signal=signal.SIGINT):
    master_fd, slave_fd = pty.openpty()
    process = None

    try:
        device = os.ttyname(slave_fd)

        # Set a known initial UART configuration
        initial = termios.tcgetattr(slave_fd)

        initial[3] |= termios.ICANON | termios.ECHO
        initial[4] = termios.B38400
        initial[5] = termios.B38400

        termios.tcsetattr(
            slave_fd, termios.TCSANOW, initial
        )

        original = termios.tcgetattr(slave_fd)

        # Start the GPS monitor
        process = subprocess.Popen(
            [str(executable), "-d", device, "-b", "9600"],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True
        )

        time.sleep(0.5)

        if process.poll() is not None:
            print("[FAIL] GPS monitor exited unexpectedly")
            return False

        # Verify that UART configuration changed
        active = termios.tcgetattr(slave_fd)

        configured = (
            active[4] == termios.B9600
            and active[5] == termios.B9600
            and not (active[3] & termios.ICANON)
            and not (active[3] & termios.ECHO)
        )

        # Stop the monitor gracefully
        process.send_signal(stop_signal)
        output, _ = process.communicate(timeout=5)

        # Verify that the original configuration was restored
        restored = termios.tcgetattr(slave_fd)

        passed = (
            configured
            and restored == original
            and process.returncode == 0
        )

        print(
            f"[{'PASS' if passed else 'FAIL'}] "
            f"Original UART configuration restored after {stop_signal.name}"
        )

        if not passed:
            print("Original:", original)
            print("Active:", active)
            print("Restored:", restored)
            print(output)

        return passed

    finally:
        if process is not None and process.poll() is None:
            process.kill()
            process.communicate()

        os.close(master_fd)
        os.close(slave_fd)

def test_uart_flush(executable):
    master_fd, slave_fd = pty.openpty()
    process = None

    try:
        device = os.ttyname(slave_fd)

        # Generate a valid NMEA sentence
        def nmea_sentence(body):
            checksum = 0

            for char in body:
                checksum ^= ord(char)

            return f"${body}*{checksum:02X}\r\n".encode("ascii")

        stale_message = nmea_sentence(
            "GPGGA,111111,4807.038,N,01131.000,E,"
            "1,08,0.9,545.4,M,46.9,M,,"
        )

        fresh_message = nmea_sentence(
            "GPGGA,222222,4807.038,N,01131.000,E,"
            "1,08,0.9,545.4,M,46.9,M,,"
        )

        # Disable canonical mode and echo before queuing data
        initial = termios.tcgetattr(slave_fd)
        initial[3] &= ~(termios.ICANON | termios.ECHO)

        termios.tcsetattr(
            slave_fd, termios.TCSANOW, initial
        )

        # Queue stale data before starting the monitor
        os.write(master_fd, stale_message)
        time.sleep(0.2)

        process = subprocess.Popen(
            [str(executable), "-d", device],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True
        )

        time.sleep(0.5)

        # Send fresh data after UART initialization
        os.write(master_fd, fresh_message)
        time.sleep(1)

        process.send_signal(signal.SIGINT)
        output, _ = process.communicate(timeout=5)

        passed = (
            "11:11:11" not in output
            and "22:22:22" in output
            and "FIX OK (GPS)" in output
            and process.returncode == 0
        )

        print(
            f"[{'PASS' if passed else 'FAIL'}] "
            "Stale UART input discarded"
        )

        if not passed:
            print(output)

        return passed

    finally:
        if process is not None and process.poll() is None:
            process.kill()
            process.communicate()

        os.close(master_fd)
        os.close(slave_fd)
def main():
    print("\nGPS UART Monitor - CR-11 Tests")
    print("=" * 45)

    with tempfile.TemporaryDirectory() as temp_dir:
        executable = Path(temp_dir) / "gps_monitor_test"

        subprocess.run(
            [
                "gcc",
                "-std=c11",
                "-Wall",
                "-Wextra",
                "-Wpedantic",
                "-Werror",
                "main.c",
                "uart.c",
                "nmea.c",
                "display.c",
                "-o",
                str(executable)
            ],
            check=True
        )

        results = [
            test_uart_restore(executable, signal.SIGINT),
            test_uart_restore(executable, signal.SIGTERM),
            test_uart_restore(executable, signal.SIGHUP),
            test_uart_flush(executable)
        ]

    print("=" * 45)
    print(f"Results: {sum(results)}/{len(results)} passed")

    return 0 if all(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
