"""
GPS UART Monitor - Automated Regression Tests
CR-01: Cold Start and Watchdog validation
"""

import os
import pty
import signal
import subprocess
import tempfile
import time
from pathlib import Path


def nmea_sentence(body):
    """Generate an NMEA sentence with a valid checksum."""
    checksum = 0

    for char in body:
        checksum ^= ord(char)

    return f"${body}*{checksum:02X}\r\n".encode("ascii")


def send_message(master_fd, body):
    """Send a simulated GPS message through the PTY."""
    os.write(master_fd, nmea_sentence(body))


def run_test(name, messages, expected, forbidden=(),
             duration=2, recovery_message=None,
             fragmented=False, batch=False,
             raw_data=None):
    """Run the GPS monitor and validate its output."""
    master_fd, slave_fd = pty.openpty()
    device = os.ttyname(slave_fd)
    process = None

    try:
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
                    str(executable),
                ],
                check=True,
            )

            process = subprocess.Popen(
                [str(executable), "-d", device],
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
            )

            time.sleep(0.5)

            start = time.monotonic()

            while time.monotonic() - start < duration:
                if process.poll() is not None:
                    break

                if raw_data is not None:
                    os.write(master_fd, raw_data)

                elif fragmented:
                    for message in messages:
                        data = nmea_sentence(message)

                        os.write(master_fd, data[:10])
                        time.sleep(0.2)

                        os.write(master_fd, data[10:25])
                        time.sleep(0.2)

                        os.write(master_fd, data[25:])

                elif batch:
                    data = b"".join(
                        nmea_sentence(message)
                        for message in messages
                    )
                    os.write(master_fd, data)

                else:
                    for message in messages:
                        send_message(master_fd, message)

                time.sleep(0.5)

            if recovery_message is not None:
                if process.poll() is None:
                    send_message(master_fd, recovery_message)
                    time.sleep(1)

            if process.poll() is None:
                process.send_signal(signal.SIGINT)

            output, _ = process.communicate(timeout=5)

            passed = (
                process.returncode == 0
                and all(item in output for item in expected)
                and all(item not in output for item in forbidden)
            )

            print(f"[{'PASS' if passed else 'FAIL'}] {name}")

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
    cold_start = "GPGGA,,,,,,0,00,99.99,,,,,,"

    valid_fix = (
        "GPGGA,123519,4807.038,N,01131.000,E,"
        "1,08,0.9,545.4,M,46.9,M,,"
    )

    invalid_time = (
        "GPGGA,999999,4807.038,N,01131.000,E,"
        "1,08,0.9,545.4,M,46.9,M,,"
    )

    print("\nGPS UART Monitor - CR-01 Tests")
    print("=" * 45)

    results = []

    results.append(
        run_test(
            "Cold Start - Empty UTC",
            [cold_start],
            ["N/A", "NO FIX"],
        )
    )

    results.append(
        run_test(
            "Valid GPS Fix",
            [valid_fix],
            ["12:35:19", "FIX OK", "48.117300"],
        )
    )

    results.append(
        run_test(
            "Continuous NO FIX messages",
            [cold_start],
            ["NO FIX"],
            forbidden=["GPS WARNING: No new GPS data received!"],
            duration=7,
        )
    )

    results.append(
        run_test(
            "Invalid GGA - Watchdog timeout",
            [invalid_time],
            ["GPS WARNING: No new GPS data received!"],
            forbidden=["FIX OK"],
            duration=7,
        )
    )

    results.append(
        run_test(
            "No GPS data - Watchdog timeout",
            [],
            ["GPS WARNING: No new GPS data received!"],
            duration=7,
        )
    )

    results.append(
        run_test(
            "Recovery after Watchdog timeout",
            [],
            [
                "GPS WARNING: No new GPS data received!",
                "FIX OK",
                "48.117300",
            ],
            duration=7,
            recovery_message=valid_fix,
        )
    )

    results.append(
        run_test(
            "Fragmented NMEA message",
            [valid_fix],
            ["12:35:19", "FIX OK", "48.117300"],
            forbidden=["GPS WARNING: No new GPS data received!"],
            fragmented=True,
        )
    )

    results.append(
        run_test(
            "Multiple NMEA messages in one batch",
            [valid_fix, cold_start],
            ["12:35:19", "FIX OK", "48.117300", "N/A", "NO FIX"],
            forbidden=["GPS WARNING: No new GPS data received!"],
            batch=True,
        )
    )

    results.append(
        run_test(
            "Noise before valid NMEA",
            [],
            ["FIX OK", "48.117300"],
            raw_data=b"INVALID_NOISE_123"
                     + nmea_sentence(valid_fix),
        )
    )

    results.append(
        run_test(
            "Truncated NMEA followed by valid NMEA",
            [],
            ["FIX OK", "48.117300"],
            raw_data=b"$GPGGA,123519,4807."
                     + nmea_sentence(valid_fix),
        )
    )

    # CR-16: Invalid checksum handling
    valid_sentence = nmea_sentence(valid_fix)

    bad_checksum = (
        valid_sentence[:-4]
        + (b"00" if valid_sentence[-4:-2] != b"00" else b"FF")
        + b"\r\n"
    )

    results.append(
        run_test(
            "Invalid Checksum - Watchdog timeout",
            [],
            ["GPS WARNING: No new GPS data received!"],
            forbidden=["FIX OK"],
            duration=7,
            raw_data=bad_checksum,
        )
    )

    # CR-16: Binary noise before valid NMEA
    results.append(
        run_test(
            "Binary Noise - NMEA Resynchronization",
            [],
            ["FIX OK", "48.117300"],
            raw_data=b"\x00\xFF" + nmea_sentence(valid_fix),
        )
    )

    # CR-14: Overlong NMEA sentence handling
    overlong_sentence = nmea_sentence(
        valid_fix + "A" * 300
    )

    results.append(
        run_test(
            "Overlong NMEA - Watchdog timeout",
            [],
            ["GPS WARNING: No new GPS data received!"],
            forbidden=["FIX OK"],
            duration=7,
            raw_data=overlong_sentence,
        )
    )

    results.append(
        run_test(
            "Overlong NMEA followed by valid NMEA",
            [],
            ["FIX OK", "48.117300"],
            raw_data=overlong_sentence
                     + nmea_sentence(valid_fix),
        )
    )

    results.append(
        run_test(
            "Overlong NMEA without newline - Resynchronization",
            [],
            ["FIX OK", "48.117300"],
            raw_data=overlong_sentence.rstrip(b"\r\n")
                     + nmea_sentence(valid_fix),
        )
    )

    fix_quality_cases = {
        2: "DGPS FIX",
        3: "PPS FIX",
        4: "RTK FIXED",
        5: "RTK FLOAT",
        6: "ESTIMATED (Dead Reckoning)",
        7: "MANUAL INPUT",
        8: "SIMULATION",
    }

    for quality, status in fix_quality_cases.items():
        message = (
            "GPGGA,123519,4807.038,N,01131.000,E,"
            f"{quality},08,0.9,545.4,M,46.9,M,,"
        )

        results.append(
            run_test(
                f"Fix Quality {quality} - {status}",
                [message],
                [f"GPS Status : {status}", "48.117300"],
                forbidden=["FIX OK"],
            )
        )

    invalid_coordinates = {
        "Hexadecimal": "0x10",
        "Scientific notation": "1e3",
        "Leading whitespace": " 4807.038",
        "Trailing whitespace": "4807.038 ",
        "Positive sign": "+4807.038",
        "Negative sign": "-4807.038",
        "Multiple decimal points": "4807.03.8",
        "Decimal point only": ".",
        "Alphabetic characters": "4807.ABC",
    }

    for name, coordinate in invalid_coordinates.items():
        message = (
            f"GPGGA,123519,{coordinate},N,01131.000,E,"
            "1,08,0.9,545.4,M,46.9,M,,"
        )

        results.append(
            run_test(
                f"Invalid Coordinate - {name}",
                [message],
                ["GPS ERROR: Invalid or missing coordinates"],
                forbidden=["FIX OK"],
            )
        )

    field_validation_cases = [
        ("Valid fields", "08", "0.9", "545.4", "M",
         ["Satellites : 08", "HDOP       : 0.90",
          "Altitude   : 545.40 meters"]),

        ("Missing satellites", "", "0.9", "545.4", "M",
         ["Satellites : N/A"]),

        ("Invalid satellites", "ABC", "0.9", "545.4", "M",
         ["Satellites : N/A"]),

        ("Negative satellites", "-5", "0.9", "545.4", "M",
         ["Satellites : N/A"]),

        ("Satellite count out of range", "100", "0.9", "545.4", "M",
         ["Satellites : N/A"]),

        ("Missing HDOP", "08", "", "545.4", "M",
         ["HDOP       : N/A"]),

        ("Negative HDOP", "08", "-0.9", "545.4", "M",
         ["HDOP       : N/A"]),

        ("Invalid HDOP", "08", "ABC", "545.4", "M",
         ["HDOP       : N/A"]),

        ("Non-finite HDOP", "08", "NaN", "545.4", "M",
         ["HDOP       : N/A"]),

        ("Missing altitude", "08", "0.9", "", "M",
         ["Altitude   : N/A"]),

        ("Invalid altitude", "08", "0.9", "ABC", "M",
         ["Altitude   : N/A"]),

        ("Negative altitude", "08", "0.9", "-430.5", "M",
         ["Altitude   : -430.50 meters"]),

        ("Invalid altitude unit", "08", "0.9", "545.4", "F",
         ["Altitude   : N/A"]),

        ("Missing altitude unit", "08", "0.9", "545.4", "",
         ["Altitude   : N/A"]),
    ]

    for name, satellites, hdop, altitude, unit, expected in field_validation_cases:
        message = (
            "GPGGA,123519,4807.038,N,01131.000,E,"
            f"1,{satellites},{hdop},{altitude},{unit},46.9,M,,"
        )

        results.append(
            run_test(
                f"GGA Field Validation - {name}",
                [message],
                expected + ["FIX OK (GPS)", "48.117300"],
                forbidden=["GPS ERROR"],
            )
        )

    print("=" * 45)
    print(f"Results: {sum(results)}/{len(results)} passed")

    return 0 if all(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())