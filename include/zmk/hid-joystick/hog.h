/*
 * Copyright (c) 2020 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <zmk/keys.h>
#include <zmk/hid.h>

#if IS_ENABLED(CONFIG_ZMK_HID_JOYSTICK)
#include <zmk/hid-joystick/hid_joystick.h>

int zmk_hog_send_joystick_report_to(const struct zmk_hid_joystick_instance *inst,
                                    struct zmk_hid_joystick_report_body *body);
#endif // IS_ENABLED(CONFIG_ZMK_HID_JOYSTICK)
