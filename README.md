# Edge-AI Motor Condition Monitoring

An embedded predictive-maintenance prototype for classifying motor vibration on
a Seeed Studio XIAO nRF52840 Sense and streaming compact inference telemetry over
Bluetooth Low Energy (BLE). It is designed as the edge-node foundation for an
IIoT digital twin; Raspberry Pi ingestion and visualization are a separate
gateway integration step and are not included in this firmware directory.

The firmware uses Zephyr RTOS, a queued producer-consumer pipeline, the
generated Edge Impulse model, and a BLE notification characteristic. Its
separation of acquisition, inference, and transport helps keep the sensor
producer responsive while the consumer performs inference.

> **Implementation accuracy:** This README describes the checked-in source and
> configuration, not aspirational design targets. In particular, the current
> firmware polls with a Zephyr software timer, processes 400-sample windows,
> does not calculate the BLE RMS/frequency fields, and still enables system
> heaps. See [Current limitations](#current-limitations-and-next-steps).

## At a glance

| Area | Current implementation |
|---|---|
| Edge board | Seeed Studio XIAO BLE (Sense), nRF52840, ARM Cortex-M4F |
| Sensor | Onboard LSM6DS3TR-C 6-axis IMU; this application reads accelerometer XYZ |
| RTOS | Zephyr |
| Acquisition | Priority-5 producer, periodic 2.5 ms Zephyr timer, static `k_msgq` |
| Inference | 400 accelerometer samples (1 second at the configured 400 Hz poll cadence), Edge Impulse spectral features, compiled EON int8 classifier, K-Means anomaly score |
| BLE | GATT notifications queued through Zephyr work |
| Gateway | Raspberry Pi 4B running Fedora or Debian is the intended receiver; gateway software is not part of this repository |

## System architecture

```mermaid
flowchart LR
    IMU["LSM6DS3TR-C<br/>accelerometer XYZ"] --> TIMER["Zephyr timer poll<br/>2.5 ms period"]
    TIMER --> PRODUCER["Producer thread<br/>priority 5<br/>WDT feed"]
    PRODUCER --> IQ[("Static IMU k_msgq<br/>256 samples")]
    IQ --> CONSUMER["Consumer thread<br/>priority 10<br/>400-sample window"]
    CONSUMER --> DSP["Edge Impulse<br/>spectral feature extraction"]
    DSP --> KMEANS["K-Means anomaly score"]
    DSP --> EON["Compiled EON<br/>int8 classifier"]
    KMEANS --> RESULT["State + score"]
    EON --> RESULT
    RESULT --> TQ[("BLE telemetry k_msgq<br/>4 packets")]
    TQ --> WORK["Zephyr system workqueue"]
    WORK --> NOTIFY["GATT notification"]
    NOTIFY --> TABLET["Tablet BLE client"]
    NOTIFY -. planned gateway integration .-> PI["Raspberry Pi 4B"]
```

The producer and consumer exchange complete `imu_sample` values through a
bounded Zephyr message queue. If that queue fills, the producer removes the
oldest item and attempts to enqueue the newest sample. The consumer uses the
sample sequence number to discard a partially collected inference window when
it detects a gap.

```mermaid
sequenceDiagram
    participant T as Zephyr timer
    participant P as Producer (priority 5)
    participant Q as IMU k_msgq
    participant C as Consumer (priority 10)
    participant EI as Edge Impulse DSP + EON
    participant BQ as BLE telemetry k_msgq
    participant W as System workqueue
    participant G as BLE central

    loop Every 2.5 ms (software timer)
        T->>P: Wake producer
        P->>P: Feed watchdog; fetch accelerometer XYZ
        P->>Q: Enqueue sample + sequence
    end
    loop Until 400 contiguous samples
        Q->>C: Dequeue IMU sample
    end
    C->>EI: Extract features, score K-Means, invoke EON
    EI-->>C: Winning class + confidence + anomaly score
    C->>BQ: Queue 8-byte telemetry
    BQ->>W: Submit work
    W->>G: GATT notification
```

## Hardware

- **Edge node:** Seeed Studio XIAO nRF52840 Sense
  - Nordic nRF52840, ARM Cortex-M4F
  - BLE radio and onboard IMU
- **IMU:** LSM6DS3TR-C
  - Firmware reads the three accelerometer axes in SI units via Zephyr's
    sensor API.
  - The board also contains a gyroscope, but the current model input is
    accelerometer XYZ only.
- **Intended gateway:** Raspberry Pi 4B running Fedora or Debian.
  - Any BLE central can receive the current GATT notifications; this directory
    does not yet include a Raspberry Pi receiver, database, dashboard, or
    digital-twin service.

No external sensor wiring is required for the XIAO Sense hardware.

## Firmware architecture

### Sensor producer

The producer implementation is in
[src/thread1_sensor_data_getting.c](src/thread1_sensor_data_getting.c) and the
sensor access/timing code is in [src/imu.c](src/imu.c).

- Zephyr thread priority: **5**
- Thread stack: **2048 bytes**
- IMU handoff: static `k_msgq`, **256 samples**
- The LSM6DS3TR-C is configured for its 416 Hz ODR; the application polls its
  sensor API on a **2.5 ms Zephyr timer** (nominally 400 polls/s).
- A **10-second watchdog timeout** is configured through `wdt0`; the producer
  feeds it during its polling loop.
- On a full queue, the producer discards the oldest queued sample to keep data
  recent rather than blocking acquisition.

The timer is a Zephyr software timer, not a sensor data-ready interrupt or a
claim of cycle-exact hardware sampling. The sensor ODR and application poll
cadence are different, and timer scheduling/I2C access introduce timing
jitter.

### Inference consumer

The consumer implementation is in
[src/thread2_dsp_consumer.c](src/thread2_dsp_consumer.c), with the C-compatible
inference interface in [include/ei_inference.h](include/ei_inference.h).

- Zephyr thread priority: **10**
- Thread stack: **8192 bytes**, with floating-point context enabled
- Collects **400 XYZ samples**, or **1200 interleaved float values**, per
  inference window. At the nominal model rate of 400 Hz this is a one-second
  window; it is not a 128-sample window.
- Detects discontinuities using the producer sequence number and resets an
  incomplete window after a detected gap.
- Runs Edge Impulse's generated spectral-analysis feature extraction, then:
  1. Computes the model's trained K-Means anomaly score from its configured
     feature axes.
  2. Quantizes/invokes the generated compiled EON int8 classifier for `off`,
     `normal`, and `misaligned`.
- Sends state and score to BLE. The separate hand-written RMS/FFT monitor was
  removed; no manually calculated RMS or dominant frequency is used for the
  classification.

The generated model metadata specifies 400 raw samples, three axes, 105
spectral features, three labels, and an int8 compiled model. The firmware maps
the winning label by name rather than relying on the export's label ordering.

### BLE telemetry

BLE service and notifications are implemented in [src/ble.c](src/ble.c).

- Telemetry is copied into a static Zephyr message queue with four entries.
- A `k_work` handler on Zephyr's system workqueue calls `bt_gatt_notify()`.
- The advertised device name is `XIAO-VIB`.
- Custom 128-bit service UUID:
  `12345678-1234-5678-1234-56789abcdef0`
- Custom notification characteristic UUID:
  `12345678-1234-5678-1234-56789abcdef1`

The current packed notification is **8 bytes**, corresponding to Python
`struct` format `<BHHHB`:

| Byte offset | Size | Field | Encoding |
|---:|---:|---|---|
| 0 | 1 | `fault_state` | `0` off, `1` normal, `2` misaligned, `3` anomaly |
| 1–2 | 2 | `anomaly_score_x100` | Unsigned 16-bit little-endian. For states 0–2 this is winning class confidence × 100; for state 3 it is anomaly score × 100. |
| 3–4 | 2 | `dominant_freq_hz` | Unsigned 16-bit little-endian; currently sent as zero |
| 5–6 | 2 | `rms_vibration_mg` | Unsigned 16-bit little-endian; currently sent as zero |
| 7 | 1 | `sequence_id` | Rolling packet counter; wraps from 255 to 0 |

Use a BLE GATT client such as nRF Connect on a tablet: connect to `XIAO-VIB`,
find the custom characteristic, and enable notifications. The app displays
bytes; it does not automatically translate the state byte into a label.

### Memory and allocation

The inference wrapper contains a 32 KiB, 16-byte-aligned static bump allocator
in `.bss` for Edge Impulse allocations. However, the current
[prj.conf](prj.conf) also enables Picolibc/common `malloc` and configures a
32 KiB Zephyr heap. Therefore, the current application is **not strictly
zero-heap**; the static Edge Impulse pool does not by itself prove that every
SDK or C++ library path avoids the general heap. This should be audited before
describing the firmware as heap-free or production-certified.

## Build and flash

Build from a configured Zephyr workspace with the Zephyr SDK and `west`
installed. This application lives under the Zephyr tree at
`zephyr/samples/basic/predictive_analysis`.

```sh
cd "$ZEPHYR_BASE/samples/basic/predictive_analysis"
west build -p always -b xiao_ble/nrf52840/sense .
west flash
```

The exported Edge Impulse model and SDK are under [motor-check/](motor-check/).
They are compiled by the application's CMake configuration. The generated
Edge Impulse files carry their own applicable licensing and subscription
terms; review those terms before redistributing the model or SDK.

## Current limitations and next steps

These are useful follow-ups for turning the prototype into a more complete
predictive-maintenance / digital-twin system:

1. **Validate acquisition timing.** Use the IMU data-ready signal or a
   hardware-timed sampling path if deterministic sampling is required. The
   present 416 Hz sensor ODR and 400 Hz software polling are not synchronized.
2. **Choose and validate anomaly decision semantics.** The current wrapper
   emits state `3` only when `anomaly_score > 1.0`; otherwise it emits the
   classifier's winning class. Validate that threshold against held-out motor
   data and expose the raw anomaly score during model evaluation if needed.
3. **Make telemetry self-describing.** Frequency and RMS slots are currently
   zero-filled. Either keep them reserved and document that behavior (as here),
   or version the BLE payload before repurposing them.
4. **Complete the gateway.** Add a Raspberry Pi BLE central service, reliable
   reconnection and buffering, storage, and a visualization/digital-twin view.
5. **Review bounded-resource behavior.** Measure queue high-water marks,
   sample drops, inference latency, stack high-water usage, and BLE notification
   failures on target hardware.
6. **Decide on heap policy.** If zero-heap behavior is a requirement, disable
   the configured general heap only after auditing all Edge Impulse, EON,
   standard-library, and Zephyr allocations and confirming startup/inference
   behavior on the target.

This capstone is an engineering prototype, not a safety-certified motor
protection controller or a validated industrial product.
