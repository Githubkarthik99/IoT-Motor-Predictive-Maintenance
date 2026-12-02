# IIoT Predictive Maintenance Digital Twin

A real-time, edge-to-gateway Predictive Maintenance (PdM) system for industrial motors. Running on a single-core ARM Cortex-M4F with **Zephyr RTOS**, the edge node performs 400 Hz vibration acquisition, CMSIS-DSP spectral analysis, and Int8 TinyML inference without starving Bluetooth Low Energy (BLE) links, streaming compact binary telemetry to a Raspberry Pi gateway and live web dashboard.

---

## System Architecture

```mermaid
flowchart LR
    subgraph MCU["Edge Node (XIAO nRF52840 Sense | Zephyr RTOS)"]
        IMU["LSM6DS3TR-C IMU<br/>400 Hz (k_timer)"] --> T1["Producer Thread<br/>Priority 5 + WDT"]
        T1 --> Q["Lockless k_msgq"]
        Q --> T2["Consumer Thread (Priority 10)<br/>CMSIS-DSP RFFT + Int8 TFLite"]
        T2 --> BLE["BLE Workqueue<br/>8-Byte GATT Notify"]
    end

    subgraph GW["Edge Gateway (Raspberry Pi 4B)"]
        PY["Async Bleak Client<br/>(ble_run.py)"] --> DB["SQLite3 (WAL Mode)<br/>tinyml_data.db"]
        DB --> UI["Streamlit Dashboard<br/>(dash.py)"]
    end

    BLE -- "Custom 128-bit GATT" --> PY
```

---

## Key Engineering Highlights

* **Zero-Heap Deterministic Runtime:** Eliminated dynamic Picolibc `malloc`/`free` to prevent heap fragmentation and runtime HardFaults. The Edge Impulse (EON/TFLite Micro) engine runs on a custom **32 KB, 16-byte-aligned static bump allocator** mapped in `.bss`.
* **Decoupled RTOS Pipeline:** Isolated heavy DSP/ML compute from time-critical radio and sensor tasks using Zephyr `k_msgq`:
  * **Producer (`Priority 5`):** Hardware-paced `k_timer` polls the IMU at 400 Hz (2500 us intervals) and feeds a 10 s hardware watchdog (`wdt0`).
  * **Consumer (`Priority 10`):** Processes 128-sample windows using **ARM CMSIS-DSP** (Hann window + RFFT) and an **Int8 Quantized Neural Network + K-Means** anomaly detector (`off`, `normal`, `misaligned`). Lower priority guarantees instant preemption by the BLE Link Layer, preventing GATT supervision timeouts.
* **Compact Binary Telemetry:** Packs inference and spectral metrics into an **8-byte little-endian struct (`<BHHHB`)** to minimize radio airtime:
  | Byte Offset | Field | Type | Description |
  | :--- | :--- | :--- | :--- |
  | `0` | `fault_state` | `uint8_t` | Classified motor state (`off`, `normal`, `misaligned`) |
  | `1–2` | `score_x100` | `uint16_t` | AI confidence / anomaly score ($\times 100$) |
  | `3–4` | `dominant_freq_hz` | `uint16_t` | Peak spectral frequency from RFFT (Hz) |
  | `5–6` | `rms_vibration_mg` | `uint16_t` | RMS vibration magnitude (mg) |
  | `7` | `sequence_id` | `uint8_t` | Rolling packet counter for drop detection |
* **Resilient Edge Gateway:** An asynchronous `bleak` + `asyncio` daemon unpacks incoming payloads into **SQLite3 (WAL mode)** to prevent database corruption on unexpected power loss, feeding an auto-refreshing **Streamlit** Digital Twin dashboard.

---

## Tech Stack

* **Hardware:** Seeed Studio XIAO nRF52840 Sense (ARM Cortex-M4F @ 64 MHz), LSM6DS3TR-C 6-axis IMU, Raspberry Pi 4B
* **Firmware:** C / C++, Zephyr RTOS, ARM CMSIS-DSP, Edge Impulse (TFLite Micro / EON), BLE GATT
* **Gateway:** Python 3, `bleak`, `asyncio`, SQLite3 (WAL), `pandas`, `streamlit`

---

## Repository Structure

```text
├── /                                      # Zephyr RTOS MCU application
│   ├── CMakeLists.txt                     # Build configuration
│   ├── prj.conf                           # Kconfig (BLE, CMSIS-DSP, stacks, WDT)
│   └── src/
│       ├── main.c                         # Kernel init and thread spawning
│       ├── imu.c                          # LSM6DS3TR-C 400 Hz acquisition
│       ├── thread1_sensor_data_getting.c  # High-priority producer & watchdog
│       ├── thread2_dsp_consumer.c         # Low-priority DSP & ML inference
│       ├── dsp_monitor.c                  # CMSIS-DSP Hann windowing & RFFT
│       ├── ei_inference.cpp               # 16-byte aligned static tensor allocator
│       └── ble.c                          # Async BLE GATT notification worker
├── gateway/                               # Raspberry Pi Python stack
│   ├── setup_db.py                        # SQLite3 WAL schema initialization
│   ├── ble_run.py                         # Async Bleak listener & binary unpacker
│   └── dash.py                            # Live Streamlit Digital Twin UI
└── README.md
```

---

## Quick Start

### 1. Build & Flash Firmware (Zephyr)
```bash
west build -p always -b xiao_ble/nrf52840/sense
west flash
```

### 2. Run the Raspberry Pi Gateway
```bash
python3 -m venv ble_env
source ble_env/bin/activate
pip install bleak streamlit pandas

python3 setup_db.py
python3 ble_run.py
```

### 3. Launch the Live Dashboard
In a second terminal on the Raspberry Pi:
```bash
source ble_env/bin/activate
streamlit run dash.py
```
Open the printed **Network URL** (e.g., `http://<pi-ip>:8501`) on any device connected to the same local network.
