#include <errno.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "ble.h"

LOG_MODULE_REGISTER(ble_telemetry, LOG_LEVEL_INF);

#define UUID_MOTOR_SVC_VAL  BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdef0)
#define UUID_MOTOR_CHAR_VAL BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdef1)

static struct bt_uuid_128 motor_svc_uuid  = BT_UUID_INIT_128(UUID_MOTOR_SVC_VAL);
static struct bt_uuid_128 motor_char_uuid = BT_UUID_INIT_128(UUID_MOTOR_CHAR_VAL);

K_MSGQ_DEFINE(telemetry_queue, sizeof(struct motor_telemetry_payload), 4, 4);

static void ccc_cfg_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
    ARG_UNUSED(attr);
    LOG_INF("Notifications %s", (value == BT_GATT_CCC_NOTIFY) ? "enabled" : "disabled");
}

BT_GATT_SERVICE_DEFINE(motor_svc,
    BT_GATT_PRIMARY_SERVICE(&motor_svc_uuid),
    BT_GATT_CHARACTERISTIC(&motor_char_uuid.uuid, BT_GATT_CHRC_NOTIFY,
                           BT_GATT_PERM_NONE, NULL, NULL, NULL),
    BT_GATT_CCC(ccc_cfg_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE)
);

static const struct bt_data ad[] = {
    BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
    BT_DATA(BT_DATA_NAME_COMPLETE, "XIAO-VIB", 8),
};

static const struct bt_data sd[] = {
    BT_DATA_BYTES(BT_DATA_UUID128_ALL, UUID_MOTOR_SVC_VAL),
};

static void telemetry_work_handler(struct k_work *work)
{
    struct motor_telemetry_payload payload;
    ARG_UNUSED(work);

    while (k_msgq_get(&telemetry_queue, &payload, K_NO_WAIT) == 0) {
        bt_gatt_notify(NULL, &motor_svc.attrs[2], &payload, sizeof(payload));
    }
}
K_WORK_DEFINE(telemetry_work, telemetry_work_handler);

static void adv_work_handler(struct k_work *work)
{
    ARG_UNUSED(work);
    bt_le_adv_start(BT_LE_ADV_CONN_FAST_1, ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));
}
K_WORK_DEFINE(adv_work, adv_work_handler);

static void connected(struct bt_conn *conn, uint8_t err)
{
    ARG_UNUSED(conn);
    if (!err) {
        LOG_INF("BLE Connected");
    }
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
    ARG_UNUSED(conn);
    LOG_INF("BLE Disconnected (0x%02x)", reason);
    k_work_submit(&adv_work);
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
    .connected = connected,
    .disconnected = disconnected,
};

int ble_telemetry_init(void)
{
    int err = bt_enable(NULL);
    if (err) {
        return err;
    }
    k_work_submit(&adv_work);
    return 0;
}

int ble_send_telemetry(const struct motor_telemetry_payload *payload)
{
    if (!payload) {
        return -EINVAL;
    }
    if (k_msgq_put(&telemetry_queue, payload, K_NO_WAIT) < 0) {
        return -ENOBUFS;
    }
    k_work_submit(&telemetry_work);
    return 0;
}