# GPS UART Monitor – BeagleBone Green

## Project Overview

A modular GPS monitoring application written in C for the BeagleBone Green running embedded Linux. The application receives NMEA sentences over UART, validates message checksums, parses GGA sentences, and displays positioning information in real time.

The application separates UART management, NMEA parsing, terminal display, and application control into independent modules to improve maintainability, testability, and portability.

## Key Features

- UART communication using the Linux `termios` API.
- Modular software architecture with independent UART, NMEA, and display components.
- Support for `$GNGGA` and `$GPGGA` NMEA sentences.
- XOR-based NMEA checksum validation.
- Buffered UART reading to reduce system call overhead.
- NMEA sentence resynchronization following noise or incomplete messages.
- Coordinate conversion from degrees and decimal minutes to decimal degrees.
- Validation of UTC time, fix quality, coordinates, satellite count, HDOP, and altitude.
- Support for GPS fix quality values from 0 to 8.
- Real-time terminal display of GPS positioning information.
- Communication timeout detection using `poll()` and `CLOCK_MONOTONIC`.
- Runtime configuration of the UART device, baud rate, and communication timeout.
- Graceful shutdown using `SIGINT`, `SIGTERM`, and `SIGHUP`.
- Restoration of the original UART configuration during shutdown.
- Native and ARM cross-compilation using Makefile.
- Automated integration tests, unit tests, and performance benchmarking.

## Hardware and Development Environment

- BeagleBone Green running Debian Linux
- OzzMaker BerryGPS-IMU-4 GPS module
- Jumper wires and USB cable
- Ubuntu Linux development environment
- Visual Studio Code
- GCC and GNU Make
- ARM GNU/Linux cross-compiler
- Python 3 and Linux pseudo-terminals (PTY)
- strace, SSH and SCP

### Hardware Connections

| GPS Module | BeagleBone Green | Description           |
|------------|------------------|-----------------------|
| TX         | P9_26 (UART1_RX) | GPS data transmission |
| VCC        | P9_3 (3.3V)      | Power supply          |
| GND        | P9_1 (GND)       | Common ground         |

The GPS module continuously transmits NMEA sentences through its TX pin. The GPS RX pin is not required because the application only receives data.

### UART1 Pin Configuration (Pinmux)

Before running the application, the UART1 pins must be configured for UART operation on the BeagleBone Green.

On Debian images that support the `config-pin` utility, configure UART1 using:

```bash
sudo config-pin P9_24 uart
sudo config-pin P9_26 uart
```

Verify the pin configuration:

```bash
config-pin -q P9_24
config-pin -q P9_26
```

Verify that the UART1 device is available:

```bash
ls -l /dev/ttyS1
```

To verify incoming GPS data, configure the serial port and read the raw NMEA sentences:

```bash
sudo stty -F /dev/ttyS1 9600 raw -echo
sudo cat /dev/ttyS1
```

Press Ctrl+C to stop reading.

Depending on the Debian image, UART1 may instead require the BB-UART1-00A0 device tree overlay to be enabled in `/boot/uEnv.txt`, followed by a reboot.

### UART Configuration

| Parameter             | Default Value    |
|-----------------------|------------------|
| Interface             | UART1            |
| Linux device          | `/dev/ttyS1`     |
| Baud rate             | 9600             |
| Data bits             | 8                |
| Parity                | None             |
| Stop bits             | 1                |
| Flow control          | Disabled         |
| Mode                  | Raw              |
| Read buffer size      | 256 bytes        |
| Poll timeout          | 500 milliseconds |   
| Communication timeout | 5 seconds        |

The UART device, baud rate, and communication timeout can be configured at runtime.

### Running Without Root Privileges

On Debian-based systems, access to serial devices is typically controlled by the `dialout` group.

Check the UART device permissions:

```bash
ls -l /dev/ttyS1
```

If the device belongs to the `dialout` group, add your user to that group:

```bash
sudo usermod -aG dialout "$USER"
```

Log out and log back in for the group membership changes to take effect.

Verify the updated group membership:

```bash
groups
```

Once the required permissions are configured and the application has been built, run it without root privileges:

```bash
./gps_monitor
```

Root privileges may still be required for initial hardware and pinmux configuration, depending on the Linux image.

## Software Architecture

The application is divided into four modules, each responsible for a specific part of the system.

| Module                    | Responsibility                                                                                                                   |
|---------------------------|----------------------------------------------------------------------------------------------------------------------------------|
| `main.c`                  | Runtime configuration, signal handling, buffered data reception, sentence assembly, watchdog monitoring, and application control |
| `uart.c` / `uart.h`       | UART initialization, serial configuration, input flushing, configuration restoration, and device cleanup                         |
| `nmea.c` / `nmea.h`       | NMEA checksum validation, GGA parsing, field validation, and coordinate conversion                                               |
| `display.c` / `display.h` | Terminal output, GPS positioning information, communication warnings, and application status messages                            |

### Module Dependencies

```mermaid
flowchart TD
    A[main.c - Application Control]
    B[uart.c - UART Management]
    C[nmea.c - NMEA Parser]
    D[display.c - Terminal Display]

    A --> B
    A --> C
    A --> D
    C -->|GPS data structure| D
```

The NMEA parser can be compiled and tested independently without UART hardware or terminal display dependencies.

### Main Functions

| Function | Module | Responsibility |
|----------|--------|----------------|
| `main()` | main | Application control and event loop |
| `handle_signal()` | main | Requests graceful application termination |
| `uart_open()` | UART | Opens and configures the serial device |
| `uart_close()` | UART | Restores the original configuration and closes the device |
| `validate_checksum()` | NMEA | Validates the hexadecimal NMEA checksum using XOR |
| `convert_coordinate()` | NMEA | Converts and validates geographic coordinates |
| `parse_gga()` | NMEA | Parses and validates GGA fields |
| `display_startup()` | Display | Displays application startup information |
| `display_gps_data()` | Display | Displays parsed GPS positioning information |
| `display_coordinate_error()` | Display | Reports invalid or missing coordinates |
| `display_timeout()` | Display | Displays communication timeout warnings |
| `display_shutdown()` | Display | Displays application termination messages |

Internal helper functions and application state are declared
with `static` linkage where appropriate. Module header files
expose only the public interfaces required by other modules.

### Application Workflow

```mermaid
flowchart TD
    A[Parse runtime configuration] --> B[Register signal handlers]
    B --> C[Open and configure UART]
    C --> D[Wait for data using poll]
    D --> E[Read available bytes into buffer]
    E --> F[Assemble NMEA sentences]
    F --> G{Complete sentence?}
    G -->|Yes| H[Parse and validate GGA]
    H --> I{Parser result}
    I -->|Valid| J[Display GPS data and reset watchdog]
    I -->|Invalid coordinates| K[Display coordinate error]
    I -->|Invalid message| L[Ignore message]
    G -->|No| M[Check communication timeout]
    J --> M
    K --> M
    L --> M
    M --> N{Shutdown requested?}
    N -->|No| D
    N -->|Yes| O[Restore UART configuration and close device]
```

The diagram illustrates the main data-processing path. Communication timeout monitoring also runs when no UART data arrives.

## NMEA Data Processing

The application processes GGA sentences to extract the following fields:

| Field | Description |
|-------|-------------|
| UTC time | GPS time in UTC |
| Latitude and longitude | Geographic coordinates |
| Fix quality | Positioning status |
| Satellites | Number of satellites used |
| HDOP | Horizontal dilution of precision |
| Altitude | Height above mean sea level |

Coordinates are converted using:

`Decimal degrees = Degrees + Minutes / 60`

Southern and western coordinates are represented as negative values.

### GPS Fix Quality

| Value | Displayed Status |
|-------|------------------|
| 0 | NO FIX |
| 1 | FIX OK (GPS) |
| 2 | DGPS FIX |
| 3 | PPS FIX |
| 4 | RTK FIXED |
| 5 | RTK FLOAT |
| 6 | ESTIMATED (Dead Reckoning) |
| 7 | MANUAL INPUT |
| 8 | SIMULATION |

During a GPS cold start, valid no-fix messages may contain an empty UTC field. In this case, the application displays `N/A` for the time.

Unavailable or invalid optional positioning fields, such as satellite count, HDOP, and altitude, are displayed as `N/A`.

## Error Handling

- Invalid NMEA checksums are ignored.
- Unsupported sentence types are ignored.
- Invalid UTC values and unsupported fix quality values are rejected.
- Invalid or missing coordinates are reported when a fix is indicated.
- Invalid optional positioning fields are displayed as `N/A`.
- A `NO FIX` status is displayed when the fix quality is zero.
- Incoming data is resynchronized when a new NMEA start character (`$`) is detected.
- Oversized sentences are discarded when the line buffer limit is exceeded.
- Incoming bytes are ignored until a new NMEA start character (`$`) is detected.
- Resynchronization also works when an oversized sentence is missing its terminating newline.
- The communication watchdog is reset only after a valid GGA message is processed.
- Valid no-fix messages also reset the communication watchdog.
- A communication warning is displayed when no valid GGA message arrives within the configured timeout.
- UART and system call errors are handled with diagnostic messages and resource cleanup.
- The original UART configuration is restored during normal shutdown.
- SIGINT, SIGTERM, and SIGHUP request graceful application termination.

## Build and Run

### Development Dependencies

On Ubuntu or Debian-based development systems:

```bash
sudo apt update
sudo apt install build-essential python3 strace
```

### Native Compilation

Build the application using:

```bash
make
```

The Makefile compiles all four source modules and links them into the `gps_monitor` executable.

The application is compiled using the following compiler flags:

```text
-std=c11 -Wall -Wextra -Wpedantic -Werror
```

Automatic header dependency tracking is enabled using `-MMD` and `-MP`.

To remove generated build files:

```bash
make clean
```

### ARM Cross Compilation

Install the ARM cross-compiler on the development machine:

```bash
sudo apt install gcc-arm-linux-gnueabihf
```

Build the application for the BeagleBone Green:

```bash
make clean
make CROSS_COMPILE=arm-linux-gnueabihf-
```

Verify the executable architecture:

```bash
file gps_monitor
```

Expected architecture:

```text
ELF 32-bit LSB pie executable, ARM, EABI5
```

Transfer the executable to the BeagleBone Green using SCP:

```bash
scp gps_monitor debian@192.168.7.2:~/
```

Connect to the target:

```bash
ssh debian@192.168.7.2
```

Run the application on the target:

```bash
./gps_monitor
```

The username and IP address should be adjusted according to the target configuration.

The target must provide compatible ARM Linux runtime libraries because the executable is dynamically linked.

### Switching Back to Native Compilation

When switching between ARM and native builds, clean the existing build artifacts before recompiling:

```bash
make clean
make
```

Verify the executable architecture:

```bash
file gps_monitor
```

On an x86-64 development machine, the expected architecture is:

```text
ELF 64-bit LSB pie executable, x86-64
```

### Runtime Configuration

Display the available command-line options:

```bash
./gps_monitor -h
```

| Option | Description | Default |
|--------|-------------|---------|
| `-d DEVICE` | UART device path | `/dev/ttyS1` |
| `-b BAUD` | UART baud rate | 9600 |
| `-t SECONDS` | Communication timeout | 5 seconds |
| `-h` | Display help | - |

Supported baud rates:

```text
4800, 9600, 19200, 38400, 57600, 115200
```

The communication timeout supports values from 0.1 to 3600 seconds.

Run using the default configuration:

```bash
./gps_monitor
```

Run using a custom configuration:

```bash
./gps_monitor -d /dev/ttyS1 -b 9600 -t 10
```

Press `Ctrl+C` to stop the application.

## Example Output

Illustrative GPS data:

```text
========================================
             GPS LIVE DATA
========================================
 UTC Time   : 12:34:56
 Latitude   : 48.117300 degrees
 Longitude  : 11.516667 degrees
 Satellites : 08
 HDOP       : 0.90
 Altitude   : 545.40 meters
 GPS Status : FIX OK (GPS)
========================================
```

### GPS Cold Start

```text
========================================
             GPS LIVE DATA
========================================
 UTC Time   : N/A
 GPS Status : NO FIX
 Waiting for satellite positioning...
========================================
```

### Communication Timeout

```text
========================================
             GPS LIVE DATA
========================================
 GPS WARNING: No new GPS data received!
 Waiting for GPS connection...
========================================
```

## Testing

### Physical Hardware Testing

The initial implementation was successfully tested on BeagleBone Green with a physical GPS module, demonstrating:

- UART data reception.
- NMEA GGA parsing.
- Live positioning updates.
- Communication timeout detection.
- Graceful shutdown.

The updated modular implementation was subsequently validated in an Ubuntu development environment using automated software tests.

The physical BeagleBone Green was no longer available during the code review improvements. Therefore, the updated modular implementation has not been retested on the physical target.

### Automated Integration Tests

Linux pseudo-terminals (PTY) simulate UART communication and allow NMEA messages to be supplied without physical GPS hardware.

Build the native executable before running the tests:

```bash
make clean
make
```

Run the GPS integration tests:

```bash
python3 test_gps.py
```

Run the runtime configuration tests:

```bash
python3 test_runtime_config.py
```

Run the UART configuration and signal handling tests:

```bash
python3 test_uart_config.py
```

### Independent NMEA Unit Tests

The NMEA parser can be tested independently of the UART and display modules.

Compile the unit tests:

```bash
gcc -std=c11 -Wall -Wextra -Wpedantic -Werror \
    test_nmea.c nmea.c -o test_nmea -lm
```

Run the tests:

```bash
./test_nmea
```

The unit tests directly validate parser return values and extracted GPS data.

### NMEA Log Replay

The project includes a synthetic NMEA sample log and a replay script that allows the GPS monitor to be demonstrated without physical GPS hardware.

Build the application:

```bash
make
```

Run the replay script:

```bash
python3 replay_nmea.py
```

The script creates a virtual UART using a Linux pseudo-terminal (PTY) and sends one NMEA sentence per second to the GPS monitor.

The sample log includes:

- Cold-start GGA with an empty UTC field.
- Valid GPS fix.
- Invalid checksum.
- Invalid coordinate with a valid checksum.
- Recovery after corrupted input.

The replay script uses only Python standard library modules and does not require socat.

### Test Results

| Test Suite | Passed | Total |
|------------|--------|-------|
| GPS integration tests | 45 | 45 |
| Runtime configuration tests | 11 | 11 |
| UART configuration tests | 4 | 4 |
| Independent NMEA unit tests | 16 | 16 |
| **Total** | **76** | **76** |


All 76 automated checks passed in the Ubuntu development environment, including cold-start handling, invalid checksums, binary noise, oversized sentences, runtime configuration, UART restoration, and independent NMEA parsing.

### Hardware Validation Status

The initial version of the GPS monitor was successfully tested on the BeagleBone Green with the BerryGPS-IMU-4 module.

The updated version was validated using automated PTY-based integration tests, independent NMEA unit tests, and native and ARM cross-compilation.

The physical hardware was no longer available after the code review, so hardware regression testing of the updated version could not be performed.

The included NMEA sample log contains synthetic data rather than a real hardware recording, ensuring reproducibility without exposing private location information.

### Build Validation

| Build Configuration | Architecture | Result |
|---------------------|--------------|--------|
| Native compilation | x86-64 | Passed |
| Cross compilation | ARM 32-bit | Passed |
| Independent NMEA compilation | x86-64 | Passed |

All build configurations completed without compiler warnings or errors.

ARM executable architecture was verified using the `file` utility. Execution on the physical ARM target was not verified following the refactoring.

## Performance Benchmark

Buffered UART reading was introduced to reduce the number of system calls compared with the previous byte-by-byte implementation.

The benchmark uses Linux pseudo-terminals and `strace` to measure UART `read()` and `poll()` system calls while processing 100 identical NMEA GGA messages.

### Benchmark Results

| Metric | Byte-by-byte | Modular Buffered |
|--------|--------------|------------------|
| UART read() calls | 6,700 | 100 |
| poll() calls | 6,702 | 102 |
| Bytes received | 6,700 | 6,700 |
| Messages processed | 100 | 100 |

### System Call Reduction

- UART `read()` calls: **98.51% reduction**
- `poll()` calls: **98.48% reduction**

Both implementations successfully processed all 100 messages and received the same number of bytes.

These results demonstrate reduced system call overhead under the tested PTY workload. They do not represent direct measurements of CPU utilization, execution latency, or physical hardware performance.

The exact system call counts may vary depending on operating system scheduling.

### Running the Benchmark

Install the required dependencies on Ubuntu or Debian:

```bash
sudo apt install build-essential python3 strace
```

Run the benchmark from the project directory:

```bash
python3 benchmark_gps.py
```

The original byte-by-byte CR-01 implementation is included in
`benchmarks/gps_monitor_CR01.c` as a reference baseline.

The benchmark automatically compiles both the baseline and the
current modular implementation, runs them using virtual UART
devices, and compares their system call counts.

No physical GPS hardware or external backup files are required.

The baseline is preserved for performance comparison only and
is not part of the current application build.

## Project Structure

```text
.
├── .gitignore              # Git exclusion rules
├── main.c                  # Application control and event loop
├── uart.c                  # UART management
├── uart.h                  # UART interface
├── nmea.c                  # NMEA parsing and validation
├── nmea.h                  # NMEA interface and GPS data structure
├── display.c               # Terminal display
├── display.h               # Display interface
├── Makefile                # Native and ARM build configuration
├── test_gps.py             # GPS integration tests
├── test_runtime_config.py  # Runtime configuration tests
├── test_uart_config.py     # UART configuration tests
├── test_nmea.c             # Independent NMEA unit tests
├── benchmark_gps.py        # Performance benchmark
├── replay_nmea.py          # NMEA log replay through virtual UART
├── benchmarks/             # Performance comparison baseline
│   └── gps_monitor_CR01.c  # Original byte-by-byte implementation
├── test_data/              # Sample test data
│   └── sample_nmea.log     # Synthetic NMEA test sentences
└── README.md               # Project documentation
```

## Technologies

C · Embedded Linux · UART · POSIX APIs · NMEA · GCC · GNU Make · ARM Cross Compilation · Modular Programming · Serial Communication · Signal Handling · Python · Unit Testing · Integration Testing · Performance Benchmarking · strace