# HID Joystick for ZMK

This module add new Joystick / Multi-axis Controller HID Usage Page for ZMK.

## What it does

It adds multiple hid usage pages to ZMK as joystick, multi-axis controller, or any vender thing.

## Installation

Include this project on your ZMK's west manifest in `config/west.yml`:

```yaml
manifest:
  ...
  projects:
    ...
    - name: zmk-hid-joystick
      remote: badjeff
      revision: main
    ...
```

Now enable the config in your `<shield>.config` file (read the Kconfig file to find out all possible options):

```conf
# Zephyr Config
CONFIG_USB_DEVICE_HID=y

# HID_0 is the keyboard, HID_1 is this joystick
CONFIG_USB_HID_DEVICE_COUNT=2

# Only for legacy setups without zmk,hid-joystick nodes
CONFIG_ZMK_HID_JOYSTICK=y

# Enable logging
CONFIG_ZMK_HID_JOYSTICK_LOG_LEVEL_DBG=y
```

While module is enabling, a new HID interface shall available. The actual value of usage page could be modified in `include/zmk/hid-joystick/hid.h`.

## How it actually works

This module is only convert input events form input subsystem into hid input reports.
See below config to explain how it cooperates with other input driver modules to setup a joystick/gamepad hid device.

ZMK modules that used and should add to your `config/west.yml` for below `shield.keymap` sample.
- [zmk-analog-input-driver](https://github.com/badjeff/zmk-analog-input-driver)

```keymap
/ {
        /* Setup input-processor to intecept input and forward to new usage page  */
        zip_fwd_to_hid_joystick: zip_forward_fwd_to_hid_joystick {
                compatible = "zmk,input-processor-fwd-to-hid-joystick";
                #input-processor-cells = <0>;
        };

        /* input listener config for joystick move mode */
	analog_input_il {
		compatible = "zmk,input-listener";
		device = <&anin0>;
                input-processors = <&zip_fwd_to_hid_joystick>;
	};

        /* Setup joystick key press behavior and listener */
        /* listerer shall forward to JOYSTICK usage page */
        jskp: hid_joystick_key_press {
                compatible = "zmk,behavior-hid-joystick-key-press";
                #binding-cells = <1>;
        };
	jskp_il {
		compatible = "zmk,input-listener";
		device = <&jskp>;
                input-processors = <&zip_fwd_to_hid_joystick>;
	};

        keymap {
                compatible = "zmk,keymap";
                DEF_layer {
                        bindings = < .... 
                        
                        &jskp 0 /* joystick 1st button */
                        &jskp 1 /* joystick 2nd button */

                        ... >;
                };
       };

};
```

## Multiple instances

Each `zmk,hid-joystick` node declares one HID interface. Its `reg` is the
instance identity; input processors select it with the matching `hid-reg`.
For example, one Joystick (`0x04`) and one Multi-Axis Controller (`0x08`) need
three USB HID devices:

```conf
CONFIG_USB_HID_DEVICE_COUNT=3
```

```keymap
/ {
        hid_joysticks {
                #address-cells = <1>;
                #size-cells = <0>;

                hid_joystick@0 {
                        compatible = "zmk,hid-joystick";
                        status = "okay";
                        reg = <0>;
                        hid-binding-num = <1>;
                        report-id = <1>;
                        usage = <0x04>; /* HID Usage: Joystick (Default) */
                };

                hid_multi_axis@1 {
                        compatible = "zmk,hid-joystick";
                        status = "okay";
                        reg = <1>;
                        hid-binding-num = <2>;
                        report-id = <1>;
                        usage = <0x08>; /* HID Usage: Multi-Axis Controller */
                };
        };

        hid_fwd_as_joystick: zip_fwd_0 {
                compatible = "zmk,input-processor-fwd-to-hid-joystick";
                #input-processor-cells = <0>;
                hid-reg = <0>; /* matches reg = <0>; above */
                feed-forward; /* forward raw data to &hid_fwd_as_multi_axis */
        };
        hid_fwd_as_multi_axis: zip_fwd_1 {
                compatible = "zmk,input-processor-fwd-to-hid-joystick";
                #input-processor-cells = <0>;
                hid-reg = <1>; /* matches reg = <1>; above */
        };

        hid_il {
                compatible = "zmk,input-listener";
                device = <&sensor>;
                input-processors = <&hid_fwd_as_joystick>, <&hid_fwd_as_multi_axis>;
        };
};
```
