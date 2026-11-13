#ifndef BLE_TELEMETRY_H
#define BLE_TELEMETRY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Eight-byte little-endian frame; decode on the gateway with <BHHHB.
 * State is the trained EI class (off=0, normal=1, misaligned=2), or 3 when
 * the trained K-Means anomaly score is above its learned cluster boundary.
 * Score is class confidence x100, or anomaly score x100 for state 3.
 * Frequency and RMS are reserved as zero until measured features are needed.
 */
enum motor_fault_state {
    MOTOR_FAULT_STATE_OFF = 0,
    MOTOR_FAULT_STATE_NORMAL = 1,
    MOTOR_FAULT_STATE_MISALIGNED = 2,
    MOTOR_FAULT_STATE_ANOMALY = 3,
};

struct __attribute__((packed)) motor_telemetry_payload {
    uint8_t fault_state;
    uint16_t anomaly_score_x100;
    uint16_t dominant_freq_hz;
    uint16_t rms_vibration_mg;
    uint8_t sequence_id;
};

/**
 * @brief Initializes BLE and starts advertising.
 * @return 0 on success, negative error code on failure.
 */
int ble_telemetry_init(void);

/**
 * @brief Queue one telemetry frame for non-blocking BLE transmission.
 * @return 0 if queued, -ENOBUFS if the static queue is full, or -EINVAL.
 */
int ble_send_telemetry(const struct motor_telemetry_payload *payload);

#ifdef __cplusplus
}
#endif

#endif /* BLE_TELEMETRY_H */