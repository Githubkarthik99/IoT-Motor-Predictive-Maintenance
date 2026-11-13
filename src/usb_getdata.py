import csv
from pathlib import Path

import numpy as np
import serial


# Capture configuration
PORT = "/dev/ttyACM0"
BAUD_RATE = 115200
OUTPUT_FILE = Path("normal.csv")
SAMPLES_PER_PAYLOAD = 512
AXES_PER_SAMPLE = 3
SAMPLE_RATE_HZ = 104
SAMPLE_PERIOD_MS = 1000 / SAMPLE_RATE_HZ
SYNC_HEADER = b"\xdd\xcc\xbb\xaa"  # Little-endian 0xAABBCCDD
CSV_HEADER = ("timestamp", "accX", "accY", "accZ")

SAMPLE_DTYPE = np.dtype("<f4")
PAYLOAD_SIZE = SAMPLES_PER_PAYLOAD * AXES_PER_SAMPLE * SAMPLE_DTYPE.itemsize


def read_last_timestamp(path: Path) -> float | None:
    """Return the last timestamp in an existing capture, or None if empty."""
    if not path.exists() or path.stat().st_size == 0:
        return None

    with path.open(newline="") as csv_file:
        reader = csv.reader(csv_file)
        if tuple(next(reader, ())) != CSV_HEADER:
            raise ValueError(f"{path} does not have the expected CSV header")

        last_row = None
        for row in reader:
            if row:
                last_row = row

    if last_row is None:
        return None

    return float(last_row[0])


def wait_for_sync(ser: serial.Serial) -> None:
    """Read the serial stream until the payload sync header is found."""
    window = bytearray()

    while True:
        byte = ser.read(1)
        if not byte:
            continue

        window.extend(byte)
        if len(window) > len(SYNC_HEADER):
            del window[0]

        if bytes(window) == SYNC_HEADER:
            return


def main() -> None:
    """Capture framed IMU batches from USB and append them to a CSV file."""
    last_timestamp = read_last_timestamp(OUTPUT_FILE)
    next_timestamp_ms = (
        0.0 if last_timestamp is None else last_timestamp + SAMPLE_PERIOD_MS
    )

    with serial.Serial(PORT, BAUD_RATE, timeout=10.0) as ser, OUTPUT_FILE.open(
        "a", newline=""
    ) as csv_file:
        ser.dtr = True
        writer = csv.writer(csv_file)

        if csv_file.tell() == 0:
            writer.writerow(CSV_HEADER)
            csv_file.flush()

        ser.reset_input_buffer()
        print(f"Listening on {PORT}; waiting for IMU payloads...")

        while True:
            wait_for_sync(ser)
            raw_payload = ser.read(PAYLOAD_SIZE)

            if len(raw_payload) != PAYLOAD_SIZE:
                print(
                    f"Incomplete payload: received {len(raw_payload)} "
                    f"of {PAYLOAD_SIZE} bytes"
                )
                continue

            samples = np.frombuffer(raw_payload, dtype=SAMPLE_DTYPE).reshape(
                SAMPLES_PER_PAYLOAD, AXES_PER_SAMPLE
            )
            writer.writerows(
                (
                    round(next_timestamp_ms + index * SAMPLE_PERIOD_MS, 3),
                    *sample.tolist(),
                )
                for index, sample in enumerate(samples)
            )
            next_timestamp_ms = round(
                next_timestamp_ms + SAMPLES_PER_PAYLOAD * SAMPLE_PERIOD_MS, 3
            )

            csv_file.flush()
            print(f"Saved {SAMPLES_PER_PAYLOAD} synchronized IMU samples.")


if __name__ == "__main__":
    try:
        main()
    except serial.SerialException as error:
        print(f"Serial error: {error}")
        print("If access is denied, check that your user can access the serial port.")
    except KeyboardInterrupt:
        print("\nCapture stopped.")
