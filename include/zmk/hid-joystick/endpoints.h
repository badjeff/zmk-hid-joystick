/*
 * Copyright (c) 2020 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <zmk/endpoints.h>

#if IS_ENABLED(CONFIG_ZMK_HID_JOYSTICK)
#include <zmk/hid-joystick/hid_joystick.h>

int zmk_endpoints_send_joystick_report_to(const struct zmk_hid_joystick_instance *inst);
#endif // IS_ENABLED(CONFIG_ZMK_HID_JOYSTICK)
