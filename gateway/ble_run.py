import asyncio
import sqlite3
import struct
from bleak import BleakClient, BleakScanner

DEVICE_MAC = "DB:85:3F:AA:A2:7A"
DEVICE_NAME = "XIAO-VIB"
TINYML_UUID = "12345678-1234-5678-1234-56789abcdef1"

STATE_MAP = {
    0: "off",
    1: "normal",
    2: "misaligned",
    3: "anomaly",
}

def insert_into_db(mac_address, ml_class, confidence, freq_hz, rms_mg, seq_id):
    conn = sqlite3.connect('tinyml_data.db')
    cursor = conn.cursor()
    cursor.execute('''
        INSERT INTO inferences (
            device_mac, ml_class, confidence,
            dominant_freq_hz, rms_vibration_mg, sequence_id
        )
        VALUES (?, ?, ?, ?, ?, ?)
    ''', (mac_address, ml_class, confidence, freq_hz, rms_mg, seq_id))
    conn.commit()
    conn.close()

def notification_handler(sender, data: bytearray):
    if len(data) != 8:
        print(f"Warning: expected 8 bytes, got {len(data)} bytes")
        return

    # Unpack C struct: <BHHHB (little-endian uint8, uint16, uint16, uint16, uint8)
    fault_state, score_x100, freq_hz, rms_mg, seq_id = struct.unpack("<BHHHB", data)

    ml_class = STATE_MAP.get(fault_state, f"unknown({fault_state})")
    confidence = score_x100 / 100.0

    insert_into_db(DEVICE_MAC, ml_class, confidence, freq_hz, rms_mg, seq_id)
    print(
        f"[Seq {seq_id:3d}] Class: {ml_class:10s} | "
        f"Score/Conf: {confidence:6.2f}% | "
        f"Freq: {freq_hz:3d} Hz | RMS: {rms_mg:4d} mg"
    )

async def run_ble_client():
    print(f"Scanning for {DEVICE_NAME} ({DEVICE_MAC})...")
    device = await BleakScanner.find_device_by_address(DEVICE_MAC, timeout=10.0)
    if device is None:
        device = await BleakScanner.find_device_by_name(DEVICE_NAME, timeout=10.0)
    if device is None:
        print("Could not find XIAO-VIB. Make sure your tablet is disconnected!")
        return

    print(f"Connecting to {device.name} ({device.address})...")
    async with BleakClient(device) as client:
        print("Connected! Subscribing to telemetry notifications...")
        await client.start_notify(TINYML_UUID, notification_handler)

        while client.is_connected:
            await asyncio.sleep(1)

if __name__ == "__main__":
    try:
        asyncio.run(run_ble_client())
    except KeyboardInterrupt:
        print("\nStopped BLE client.")
