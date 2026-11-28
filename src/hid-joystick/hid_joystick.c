/*
 * Copyright (c) 2024 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT zmk_hid_joystick

#include <string.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/init.h>
#include <zephyr/sys/util.h>

#include <zmk/hid.h>
#include <dt-bindings/zmk/modifiers.h>
#include <zmk/keymap.h>

#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(hid_joystick, CONFIG_ZMK_HID_JOYSTICK_LOG_LEVEL);

#include <zmk/hid-joystick/hid.h>
#include <zmk/hid-joystick/hid_joystick.h>

#if IS_ENABLED(CONFIG_ZMK_HID_JOYSTICK)

#if IS_ENABLED(CONFIG_ZMK_HID_JOYSTICK_LEGACY_BINDING_NUM_SET)
#define ZMK_HID_JOYSTICK_LEGACY_HID_BINDING_NUM CONFIG_ZMK_HID_JOYSTICK_HID_BINDING_NUM
#else
#define ZMK_HID_JOYSTICK_LEGACY_HID_BINDING_NUM 1
#endif

#define ZMK_HID_JOYSTICK_EMPTY_REPORT(rid)                                                         \
    {                                                                                              \
        .report_id = (rid),                                                                        \
        .body = {.d_x = 0, .d_y = 0, .d_z = 0, .d_rx = 0, .d_ry = 0, .d_rz = 0, .buttons = 0},     \
    }

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

#define DEFINE_DT_INSTANCE(n)                                                                      \
    static const struct zmk_hid_joystick_config zmk_hid_joystick_config_##n = {                    \
        .reg = DT_INST_REG_ADDR(n),                                                                \
        .hid_binding_num = DT_INST_PROP(n, hid_binding_num),                                       \
        .report_id = DT_INST_PROP(n, report_id),                                                   \
        .usage = DT_INST_PROP(n, usage),                                                           \
        .button_count = DT_INST_PROP(n, button_count),                                             \
        .ble_report_queue_size = DT_INST_PROP(n, ble_report_queue_size),                           \
    };                                                                                             \
    static struct zmk_hid_joystick_data zmk_hid_joystick_data_##n = {                              \
        .report = ZMK_HID_JOYSTICK_EMPTY_REPORT(DT_INST_PROP(n, report_id)),                       \
    };                                                                                             \
    static const struct zmk_hid_joystick_instance zmk_hid_joystick_instance_##n = {                \
        .config = &zmk_hid_joystick_config_##n,                                                    \
        .data = &zmk_hid_joystick_data_##n,                                                        \
    };

DT_INST_FOREACH_STATUS_OKAY(DEFINE_DT_INSTANCE)

#define REF_DT_INSTANCE(n) &zmk_hid_joystick_instance_##n,

const struct zmk_hid_joystick_instance *const zmk_hid_joystick_instances[] = {
    DT_INST_FOREACH_STATUS_OKAY(REF_DT_INSTANCE)};

#else /* Legacy single-instance mode */

static const struct zmk_hid_joystick_config zmk_hid_joystick_legacy_config = {
    .reg = 0,
    .hid_binding_num = ZMK_HID_JOYSTICK_LEGACY_HID_BINDING_NUM,
    .report_id = ZMK_HID_REPORT_ID__JOYSTICK,
    .usage = ZMK_HID_JOYSTICK_USAGE_LEGACY,
    .button_count = ZMK_HID_JOYSTICK_NUM_BUTTONS,
    .ble_report_queue_size = CONFIG_ZMK_HID_JOYSTICK_BLE_JOYSTICK_REPORT_QUEUE_SIZE,
};

static struct zmk_hid_joystick_data zmk_hid_joystick_legacy_data = {
    .report = ZMK_HID_JOYSTICK_EMPTY_REPORT(ZMK_HID_REPORT_ID__JOYSTICK),
};

static const struct zmk_hid_joystick_instance zmk_hid_joystick_legacy_instance = {
    .config = &zmk_hid_joystick_legacy_config,
    .data = &zmk_hid_joystick_legacy_data,
};

const struct zmk_hid_joystick_instance *const zmk_hid_joystick_instances[] = {
    &zmk_hid_joystick_legacy_instance,
};

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) */

const size_t zmk_hid_joystick_instance_count = ARRAY_SIZE(zmk_hid_joystick_instances);

/*
 * SYS_INIT return values are discarded by Zephyr, so validation cannot rely on
 * aborting startup. Keep the result here and make instance lookup fail closed;
 * USB and HOG setup call the lookup before registering anything.
 */
static bool zmk_hid_joystick_instances_valid;

static int zmk_hid_joystick_validate_instances(void) {
    zmk_hid_joystick_instances_valid = false;

    for (size_t i = 0; i < zmk_hid_joystick_instance_count; i++) {
        const struct zmk_hid_joystick_instance *a = zmk_hid_joystick_instances[i];
        if (a == NULL || a->config == NULL) {
            return -ENODEV;
        }

        if (a->config->hid_binding_num == 0) {
            LOG_ERR("Invalid joystick HID binding number 0; HID_0 is reserved");
            return -EINVAL;
        }

        for (size_t j = i + 1; j < zmk_hid_joystick_instance_count; j++) {
            const struct zmk_hid_joystick_instance *b = zmk_hid_joystick_instances[j];
            if (b == NULL || b->config == NULL) {
                return -ENODEV;
            }

            if (a->config->reg == b->config->reg) {
                LOG_ERR("Duplicate joystick reg %u", a->config->reg);
                return -EINVAL;
            }

            if (a->config->hid_binding_num == b->config->hid_binding_num) {
                LOG_ERR("Duplicate joystick HID_%u binding", a->config->hid_binding_num);
                return -EINVAL;
            }
        }
    }

    zmk_hid_joystick_instances_valid = true;
    return 0;
}

SYS_INIT(zmk_hid_joystick_validate_instances, PRE_KERNEL_1, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT);

const struct zmk_hid_joystick_instance *zmk_hid_joystick_instance_get(uint32_t reg) {
    if (!zmk_hid_joystick_instances_valid) {
        return NULL;
    }

    for (size_t i = 0; i < zmk_hid_joystick_instance_count; i++) {
        if (zmk_hid_joystick_instances[i]->config->reg == reg) {
            return zmk_hid_joystick_instances[i];
        }
    }

    return NULL;
}

static uint8_t joystick_button_count(const struct zmk_hid_joystick_instance *inst) {
    if (inst == NULL || inst->config == NULL) {
        return 0;
    }

    return MIN(inst->config->button_count, ZMK_HID_JOYSTICK_NUM_BUTTONS);
}

int zmk_hid_joystick_button_press(const struct zmk_hid_joystick_instance *inst,
                                  zmk_joystick_button_t button) {
    uint8_t button_count = joystick_button_count(inst);

    if (button >= button_count) {
        return -EINVAL;
    }

    struct zmk_hid_joystick_data *state = inst->data;
    state->button_press_counts[button]++;
    WRITE_BIT(state->explicit_buttons, button, true);
    state->report.body.buttons = state->explicit_buttons;
    LOG_DBG("JOYSTICK reg %u button %d set to 0x%02X", inst->config->reg, button,
            state->report.body.buttons);
    return 0;
}

int zmk_hid_joystick_button_release(const struct zmk_hid_joystick_instance *inst,
                                    zmk_joystick_button_t button) {
    uint8_t button_count = joystick_button_count(inst);

    if (button >= button_count) {
        return -EINVAL;
    }

    struct zmk_hid_joystick_data *state = inst->data;
    if (state->button_press_counts[button] <= 0) {
        LOG_ERR("Tried to release JOYSTICK reg %u button %d too often", inst->config->reg, button);
        return -EINVAL;
    }

    state->button_press_counts[button]--;
    if (state->button_press_counts[button] == 0) {
        WRITE_BIT(state->explicit_buttons, button, false);
    }
    state->report.body.buttons = state->explicit_buttons;
    return 0;
}

int zmk_hid_joystick_buttons_press(const struct zmk_hid_joystick_instance *inst,
                                   zmk_joystick_button_flags_t buttons) {
    uint8_t button_count = joystick_button_count(inst);

    for (zmk_joystick_button_t i = 0; i < button_count; i++) {
        if ((buttons & BIT(i)) != 0) {
            int err = zmk_hid_joystick_button_press(inst, i);
            if (err) {
                return err;
            }
        }
    }

    return 0;
}

int zmk_hid_joystick_buttons_release(const struct zmk_hid_joystick_instance *inst,
                                     zmk_joystick_button_flags_t buttons) {
    uint8_t button_count = joystick_button_count(inst);

    for (zmk_joystick_button_t i = 0; i < button_count; i++) {
        if ((buttons & BIT(i)) != 0) {
            int err = zmk_hid_joystick_button_release(inst, i);
            if (err) {
                return err;
            }
        }
    }

    return 0;
}

void zmk_hid_joystick_movement_set(const struct zmk_hid_joystick_instance *inst, int16_t x,
                                   int16_t y, int16_t z, int16_t rx, int16_t ry, int16_t rz) {
    if (inst == NULL || inst->data == NULL) {
        return;
    }

    struct zmk_hid_joystick_report_body *body = &inst->data->report.body;
    body->d_x = (int8_t)CLAMP(x, -127, 127);
    body->d_y = (int8_t)CLAMP(y, -127, 127);
    body->d_z = (int8_t)CLAMP(z, -127, 127);
    body->d_rx = (int8_t)CLAMP(rx, -127, 127);
    body->d_ry = (int8_t)CLAMP(ry, -127, 127);
    body->d_rz = (int8_t)CLAMP(rz, -127, 127);
}

void zmk_hid_joystick_movement_update(const struct zmk_hid_joystick_instance *inst, int16_t x,
                                      int16_t y, int16_t z, int16_t rx, int16_t ry, int16_t rz) {
    if (inst == NULL || inst->data == NULL) {
        return;
    }

    struct zmk_hid_joystick_report_body *body = &inst->data->report.body;
    body->d_x = (int8_t)CLAMP(body->d_x + x, -127, 127);
    body->d_y = (int8_t)CLAMP(body->d_y + y, -127, 127);
    body->d_z = (int8_t)CLAMP(body->d_z + z, -127, 127);
    body->d_rx = (int8_t)CLAMP(body->d_rx + rx, -127, 127);
    body->d_ry = (int8_t)CLAMP(body->d_ry + ry, -127, 127);
    body->d_rz = (int8_t)CLAMP(body->d_rz + rz, -127, 127);
}

void zmk_hid_joystick_clear(const struct zmk_hid_joystick_instance *inst) {
    if (inst == NULL || inst->data == NULL) {
        return;
    }

    memset(&inst->data->report.body, 0, sizeof(inst->data->report.body));
}

struct zmk_hid_joystick_report *
zmk_hid_joystick_report_get(const struct zmk_hid_joystick_instance *inst) {
    if (inst == NULL || inst->data == NULL) {
        return NULL;
    }

    return &inst->data->report;
}

#endif // IS_ENABLED(CONFIG_ZMK_HID_JOYSTICK)
