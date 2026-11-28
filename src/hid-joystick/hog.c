/*
 * Copyright (c) 2024 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT zmk_hid_joystick

#include <string.h>

#include <zephyr/settings/settings.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gatt.h>

#include <zmk/ble.h>
#include <zmk/endpoints_types.h>
#include <zmk/hog.h>
#include <zmk/hid.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(hid_joystick, CONFIG_ZMK_HID_JOYSTICK_LOG_LEVEL);

#include <zmk/hid-joystick/hid.h>
#include <zmk/hid-joystick/hid_joystick.h>
#include <zmk/hid-joystick/hog.h>

#if IS_ENABLED(CONFIG_ZMK_HID_JOYSTICK)

enum {
    HIDS_REMOTE_WAKE = BIT(0),
    HIDS_NORMALLY_CONNECTABLE = BIT(1),
};

struct hids_info {
    uint16_t version; /* version number of base USB HID Specification */
    uint8_t code;     /* country HID Device hardware is localized for. */
    uint8_t flags;
} __packed;

struct hids_report {
    uint8_t id;   /* report id */
    uint8_t type; /* report type */
} __packed;

enum {
    HIDS_INPUT = 0x01,
    HIDS_OUTPUT = 0x02,
    HIDS_FEATURE = 0x03,
};

struct zmk_hog_report_map {
    const uint8_t *data;
    size_t len;
};

struct zmk_hog_joystick_state {
    const struct zmk_hid_joystick_instance *inst;
    const struct bt_gatt_attr *input_attr;
    struct k_msgq *msgq;
    struct k_work work;
    uint8_t ctrl_point;
};

static struct hids_info info = {
    .version = 0x0000,
    .code = 0x00,
    .flags = HIDS_NORMALLY_CONNECTABLE | HIDS_REMOTE_WAKE,
};

static ssize_t read_hids_info(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
                              uint16_t len, uint16_t offset) {
    ARG_UNUSED(conn);
    return bt_gatt_attr_read(conn, attr, buf, len, offset, attr->user_data,
                             sizeof(struct hids_info));
}

static ssize_t read_hids_report_ref(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                    void *buf, uint16_t len, uint16_t offset) {
    ARG_UNUSED(conn);
    return bt_gatt_attr_read(conn, attr, buf, len, offset, attr->user_data,
                             sizeof(struct hids_report));
}

static ssize_t read_hids_report_map(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                    void *buf, uint16_t len, uint16_t offset) {
    ARG_UNUSED(conn);
    const struct zmk_hog_report_map *map = attr->user_data;
    return bt_gatt_attr_read(conn, attr, buf, len, offset, map->data, map->len);
}

static ssize_t read_hids_joystick_input_report(struct bt_conn *conn,
                                               const struct bt_gatt_attr *attr, void *buf,
                                               uint16_t len, uint16_t offset) {
    ARG_UNUSED(conn);
    const struct zmk_hog_joystick_state *state = attr->user_data;
    struct zmk_hid_joystick_report *report =
        state == NULL ? NULL : zmk_hid_joystick_report_get(state->inst);

    if (report == NULL) {
        return 0;
    }

    return bt_gatt_attr_read(conn, attr, buf, len, offset, &report->body, sizeof(report->body));
}

static void input_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value) {
    ARG_UNUSED(attr);
    ARG_UNUSED(value);
}

static ssize_t write_ctrl_point(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                const void *buf, uint16_t len, uint16_t offset, uint8_t flags) {
    ARG_UNUSED(conn);
    ARG_UNUSED(flags);
    uint8_t *value = attr->user_data;

    if (offset + len > sizeof(*value)) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    }

    memcpy(value + offset, buf, len);

    return len;
}

#if IS_ENABLED(CONFIG_ZMK_HID_IO_OUTPUT)
static ssize_t write_hids_output_report(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                        const void *buf, uint16_t len, uint16_t offset,
                                        uint8_t flags) {
    ARG_UNUSED(attr);
    ARG_UNUSED(flags);

    if (offset != 0) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    }
    if (len != sizeof(struct zmk_hid_io_output_report_body)) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    }

    struct zmk_hid_io_output_report_body *report = (struct zmk_hid_io_output_report_body *)buf;
    int profile = zmk_ble_profile_index(bt_conn_get_dst(conn));
    if (profile < 0) {
        return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
    }

    struct zmk_endpoint_instance endpoint = {.transport = ZMK_TRANSPORT_BLE,
                                             .ble = {
                                                 .profile_index = profile,
                                             }};
    zmk_hid_io_output_process_report(report, endpoint);

    return len;
}
#endif // IS_ENABLED(CONFIG_ZMK_HID_IO_OUTPUT)

static struct bt_conn *destination_connection_joystick(void) {
    struct bt_conn *conn;
    bt_addr_le_t *addr = zmk_ble_active_profile_addr();

    if (!bt_addr_le_cmp(addr, BT_ADDR_LE_ANY)) {
        LOG_WRN("Not sending, no active address for current profile");
        return NULL;
    } else if ((conn = bt_conn_lookup_addr_le(BT_ID_DEFAULT, addr)) == NULL) {
        LOG_WRN("Not sending, not connected to active profile");
        return NULL;
    }

    return conn;
}

K_THREAD_STACK_DEFINE(hog_joystick_q_stack, CONFIG_ZMK_BLE_THREAD_STACK_SIZE);
static struct k_work_q hog_joystick_work_q;

static void send_joystick_report_callback(struct k_work *work) {
    struct zmk_hog_joystick_state *state = CONTAINER_OF(work, struct zmk_hog_joystick_state, work);
    struct zmk_hid_joystick_report_body report;

    while (k_msgq_get(state->msgq, &report, K_NO_WAIT) == 0) {
        struct bt_conn *conn = destination_connection_joystick();
        if (conn == NULL || state->input_attr == NULL) {
            return;
        }

        struct bt_gatt_notify_params notify_params = {
            .attr = state->input_attr,
            .data = &report,
            .len = sizeof(report),
        };

        int err = bt_gatt_notify_cb(conn, &notify_params);
        if (err == -EPERM) {
            bt_conn_set_security(conn, BT_SECURITY_L2);
        } else if (err) {
            LOG_DBG("Error notifying %d", err);
        }

        bt_conn_unref(conn);
    }
}

static int queue_joystick_report(struct zmk_hog_joystick_state *state,
                                 struct zmk_hid_joystick_report_body *report) {
    if (state == NULL || state->msgq == NULL) {
        return -ENODEV;
    }

    for (;;) {
        int err = k_msgq_put(state->msgq, report, K_MSEC(100));
        if (err == 0) {
            break;
        }
        if (err != -EAGAIN) {
            LOG_WRN("Failed to queue joystick report to send (%d)", err);
            return err;
        }

        LOG_WRN("joystick message queue full, popping first message and queueing again");
        struct zmk_hid_joystick_report_body discarded_report;
        k_msgq_get(state->msgq, &discarded_report, K_NO_WAIT);
    }

    k_work_submit_to_queue(&hog_joystick_work_q, &state->work);
    return 0;
}

static void init_hog_state(struct zmk_hog_joystick_state *state,
                           const struct zmk_hid_joystick_instance *inst, struct k_msgq *msgq) {
    state->inst = inst;
    state->msgq = msgq;
    k_work_init(&state->work, send_joystick_report_callback);
}

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

#define DEFINE_HOG_INST(n)                                                                         \
    static const uint8_t hids_report_map_data_##n[] = ZMK_HID_JOYSTICK_REPORT_DESC(                \
        DT_INST_PROP(n, usage), DT_INST_PROP(n, report_id), DT_INST_PROP(n, button_count));        \
    static struct zmk_hog_report_map hids_report_map_##n = {                                       \
        .data = hids_report_map_data_##n,                                                          \
        .len = sizeof(hids_report_map_data_##n),                                                   \
    };                                                                                             \
    static struct hids_report hids_input_##n = {                                                   \
        .id = DT_INST_PROP(n, report_id),                                                          \
        .type = HIDS_INPUT,                                                                        \
    };                                                                                             \
    K_MSGQ_DEFINE(hog_msgq_##n, sizeof(struct zmk_hid_joystick_report_body),                       \
                  DT_INST_PROP(n, ble_report_queue_size), 4);                                      \
    static struct zmk_hog_joystick_state hog_state_##n;                                            \
    BT_GATT_SERVICE_DEFINE(                                                                        \
        hog_svc_##n, BT_GATT_PRIMARY_SERVICE(BT_UUID_HIDS),                                        \
        BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_INFO, BT_GATT_CHRC_READ, BT_GATT_PERM_READ,            \
                               read_hids_info, NULL, &info),                                       \
        BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT_MAP, BT_GATT_CHRC_READ,                         \
                               BT_GATT_PERM_READ_ENCRYPT, read_hids_report_map, NULL,              \
                               &hids_report_map_##n),                                              \
        BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT, BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,       \
                               BT_GATT_PERM_READ_ENCRYPT, read_hids_joystick_input_report, NULL,   \
                               &hog_state_##n),                                                    \
        BT_GATT_CCC(input_ccc_changed, BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT),    \
        BT_GATT_DESCRIPTOR(BT_UUID_HIDS_REPORT_REF, BT_GATT_PERM_READ_ENCRYPT,                     \
                           read_hids_report_ref, NULL, &hids_input_##n),                           \
        BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_CTRL_POINT, BT_GATT_CHRC_WRITE_WITHOUT_RESP,           \
                               BT_GATT_PERM_WRITE, NULL, write_ctrl_point,                         \
                               &hog_state_##n.ctrl_point));

#define SET_INPUT_ATTR(n)                                                                          \
    for (size_t i = 0; i < hog_svc_##n.attr_count; i++) {                                          \
        if (hog_svc_##n.attrs[i].read == read_hids_joystick_input_report) {                        \
            hog_state_##n.input_attr = &hog_svc_##n.attrs[i - 1];                                  \
        }                                                                                          \
    }

#define INIT_HOG_INST(n)                                                                           \
    do {                                                                                           \
        init_hog_state(&hog_state_##n, zmk_hid_joystick_instance_get(DT_INST_REG_ADDR(n)),         \
                       &hog_msgq_##n);                                                             \
        SET_INPUT_ATTR(n)                                                                          \
    } while (0);

#define SEND_HOG_INST(n)                                                                           \
    if (inst == zmk_hid_joystick_instance_get(DT_INST_REG_ADDR(n))) {                              \
        return queue_joystick_report(&hog_state_##n, report);                                      \
    }

DT_INST_FOREACH_STATUS_OKAY(DEFINE_HOG_INST)

int zmk_hog_send_joystick_report_to(const struct zmk_hid_joystick_instance *inst,
                                    struct zmk_hid_joystick_report_body *report) {
    if (inst == NULL || report == NULL) {
        return -EINVAL;
    }

    DT_INST_FOREACH_STATUS_OKAY(SEND_HOG_INST)
    return -ENODEV;
}

static int zmk_hog_init(void) {
    DT_INST_FOREACH_STATUS_OKAY(INIT_HOG_INST)

    static const struct k_work_queue_config queue_config = {.name = "HID Over GATT Send Work"};
    k_work_queue_start(&hog_joystick_work_q, hog_joystick_q_stack,
                       K_THREAD_STACK_SIZEOF(hog_joystick_q_stack), CONFIG_ZMK_BLE_THREAD_PRIORITY,
                       &queue_config);

    return 0;
}

#else /* Legacy single-instance mode */

static const uint8_t hids_report_map_data_legacy[] = ZMK_HID_JOYSTICK_REPORT_DESC(
    ZMK_HID_JOYSTICK_USAGE_LEGACY, ZMK_HID_REPORT_ID__JOYSTICK, ZMK_HID_JOYSTICK_NUM_BUTTONS);

static struct zmk_hog_report_map hids_report_map_legacy = {
    .data = hids_report_map_data_legacy,
    .len = sizeof(hids_report_map_data_legacy),
};

static struct hids_report hids_input_legacy = {
    .id = ZMK_HID_REPORT_ID__JOYSTICK,
    .type = HIDS_INPUT,
};

K_MSGQ_DEFINE(hog_msgq_legacy, sizeof(struct zmk_hid_joystick_report_body),
              CONFIG_ZMK_HID_JOYSTICK_BLE_JOYSTICK_REPORT_QUEUE_SIZE, 4);

static struct zmk_hog_joystick_state hog_state_legacy;

BT_GATT_SERVICE_DEFINE(
    hog_svc_legacy, BT_GATT_PRIMARY_SERVICE(BT_UUID_HIDS),
    BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_INFO, BT_GATT_CHRC_READ, BT_GATT_PERM_READ, read_hids_info,
                           NULL, &info),
    BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT_MAP, BT_GATT_CHRC_READ, BT_GATT_PERM_READ_ENCRYPT,
                           read_hids_report_map, NULL, &hids_report_map_legacy),
    BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT, BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                           BT_GATT_PERM_READ_ENCRYPT, read_hids_joystick_input_report, NULL,
                           &hog_state_legacy),
    BT_GATT_CCC(input_ccc_changed, BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT),
    BT_GATT_DESCRIPTOR(BT_UUID_HIDS_REPORT_REF, BT_GATT_PERM_READ_ENCRYPT, read_hids_report_ref,
                       NULL, &hids_input_legacy),
    BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_CTRL_POINT, BT_GATT_CHRC_WRITE_WITHOUT_RESP,
                           BT_GATT_PERM_WRITE, NULL, write_ctrl_point,
                           &hog_state_legacy.ctrl_point));

int zmk_hog_send_joystick_report_to(const struct zmk_hid_joystick_instance *inst,
                                    struct zmk_hid_joystick_report_body *report) {
    if (inst == NULL || report == NULL || inst != zmk_hid_joystick_instance_get(0)) {
        return -EINVAL;
    }

    return queue_joystick_report(&hog_state_legacy, report);
}

static int zmk_hog_init(void) {
    init_hog_state(&hog_state_legacy, zmk_hid_joystick_instance_get(0), &hog_msgq_legacy);

    for (size_t i = 0; i < hog_svc_legacy.attr_count; i++) {
        if (hog_svc_legacy.attrs[i].read == read_hids_joystick_input_report) {
            hog_state_legacy.input_attr = &hog_svc_legacy.attrs[i - 1];
        }
    }

    static const struct k_work_queue_config queue_config = {.name = "HID Over GATT Send Work"};
    k_work_queue_start(&hog_joystick_work_q, hog_joystick_q_stack,
                       K_THREAD_STACK_SIZEOF(hog_joystick_q_stack), CONFIG_ZMK_BLE_THREAD_PRIORITY,
                       &queue_config);

    return 0;
}

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) */

SYS_INIT(zmk_hog_init, APPLICATION, CONFIG_ZMK_BLE_INIT_PRIORITY);

#endif // IS_ENABLED(CONFIG_ZMK_HID_JOYSTICK)
