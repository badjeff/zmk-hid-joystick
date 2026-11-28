/*
 * Copyright (c) 2024 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#include <zmk/endpoints.h>
#include <zmk/hid.h>
#include <zmk/usb_hid.h>
#include <zmk/hog.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(hid_joystick, CONFIG_ZMK_HID_JOYSTICK_LOG_LEVEL);

#include <zmk/hid-joystick/endpoints.h>
#include <zmk/hid-joystick/hid.h>
#include <zmk/hid-joystick/hid_joystick.h>
#include <zmk/hid-joystick/usb_hid.h>
#include <zmk/hid-joystick/hog.h>

#if IS_ENABLED(CONFIG_ZMK_HID_JOYSTICK)

int zmk_endpoints_send_joystick_report_to(const struct zmk_hid_joystick_instance *inst) {
    if (inst == NULL) {
        return -EINVAL;
    }

    struct zmk_endpoint_instance current_instance = zmk_endpoint_get_selected();

    switch (current_instance.transport) {
#if IS_ENABLED(CONFIG_ZMK_USB)
    case ZMK_TRANSPORT_USB: {
        int err = zmk_usb_hid_send_joystick_report_to(inst);
        if (err) {
            LOG_ERR("FAILED TO SEND OVER USB: %d", err);
        }
        return err;
    }
#else
    case ZMK_TRANSPORT_USB:
        break;
#endif /* IS_ENABLED(CONFIG_ZMK_USB) */

#if IS_ENABLED(CONFIG_ZMK_BLE)
    case ZMK_TRANSPORT_BLE: {
        struct zmk_hid_joystick_report *joystick_report = zmk_hid_joystick_report_get(inst);
        if (joystick_report == NULL) {
            return -ENODEV;
        }
        int err = zmk_hog_send_joystick_report_to(inst, &joystick_report->body);
        if (err) {
            LOG_ERR("FAILED TO SEND OVER HOG: %d", err);
        }
        return err;
    }
#else
    case ZMK_TRANSPORT_BLE:
        break;
#endif /* IS_ENABLED(CONFIG_ZMK_BLE) */

    case ZMK_TRANSPORT_NONE: {
        LOG_ERR("Current endpoint transport: NONE");
        return 0;
    }
    }

    LOG_ERR("Unsupported endpoint transport %d", current_instance.transport);
    return -ENOTSUP;
}

#endif // IS_ENABLED(CONFIG_ZMK_HID_JOYSTICK)
