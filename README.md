# ch32-usb-morse

USB to SDIO bridge for MM6108 using a CH32V305RBT6 (with specific guidance for **nanoCH32V305**).

This works by emulating the Morse Micro USB protocol so morse_driver can interact with
an **MM6108** the same way it interacts with an **MM8108**. It leans heavily
on morse_driver source.

**WARNING: This is vibe-coded and has had limited testing. In particular, I think powersave isn't working properly.**

Requires a minor patch to morse_driver:
```
diff --git a/usb.c b/usb.c
index fe915f4..20310ef 100644
--- a/usb.c
+++ b/usb.c
@@ -108,6 +108,9 @@ struct morse_usb_command {

 /* table of devices that work with this driver */
 static const struct usb_device_id morse_usb_table[] = {
+       {
+        USB_DEVICE(MORSE_VENDOR_ID, MORSE_MM610X_PRODUCT_ID),
+        .driver_info = (unsigned long)&mm61xx_chip_series },
        {
         USB_DEVICE(MORSE_VENDOR_ID, MORSE_MM810X_PRODUCT_ID),
         .driver_info = (unsigned long)&mm81xx_chip_series },
```

## Hardware Connections (`nanoCH32V305 v1.1`)

| Signal | CH32V305 Pin | Notes |
|---|---|---|
| `USB_HS` (`D-`/`D+`) | `PB6` / `PB7` | Primary USB 2.0 HS host interface (`J1`) |
| `SD_D0`..`SD_D3` | `PC8`..`PC11` | 4-bit SDIO data (`SD_D1` = SDIO IRQ) |
| `SD_CLK` | `PC12` | SDIO clock (400 kHz init -> 24 / 48 MHz, gated off in sleep) |
| `SD_CMD` | `PD2` | SDIO command |
| `RESET_N` | `PB0` | Active-LOW open-drain reset output |
| `MM_WAKE` | `PB1` | Push-pull output to MM6108 `WAKE` (HIGH = awake, LOW = sleep) |
| `MM_BUSY` | `PB10` | Input with internal pull-down (pull-up if `BUSY_LOW=1`) from MM6108 `BUSY` |
| `LED` | `PA3` | Active-LOW status LED (see `src/led_config.h` presets) |
| `UART1_TX` | `PA9` | 115200 8N1 debug log (`DEBUG_UART=1`) |

For visual pin-to-pin wiring diagrams connecting `nanoCH32V305` to a Morse Micro `MMECH06` evaluation board, see [`docs/mmech06-nanoch32v305-wiring.png`](docs/mmech06-nanoch32v305-wiring.png) (top view) or [`docs/mmech06-bottom-nanoch32v305-wiring.png`](docs/mmech06-bottom-nanoch32v305-wiring.png) (bottom view looking directly into the female `H4` socket).

## Building, Testing & Flashing

Requires `riscv64-unknown-elf-gcc`, `make`, and initialized git submodules (`third_party/ch32fun` and `third_party/tinyusb`):

```sh
git submodule update --init
make                              # Default firmware (24 MHz SDIO, UART1 debug on)
make SDIO_HS=1                    # Enable 48 MHz High-Speed SDIO
make BUSY_LOW=1                   # Configure MM_BUSY as active-LOW
make DEBUG_UART=0                 # Disable USART1 debug output
make LED_PRESET=LED_PRESET_PUCK_FGH100MH
make test                         # Run host-native ASan/UBSan test suites
make test-uml                     # Boot UML kernel and test real morse.ko (CONFIG_MORSE_USB=y)
make clean-uml                    # Remove UML kernel and test artifacts
make flash-isp                    # Flash via wchisp
make flash-swd                    # Flash via minichlink
```

## Licensing & Provenance

This project is licensed under the **GNU General Public License v2.0** (see [`LICENSE`](LICENSE)), with component-level provenance and third-party notices detailed below.

### Morse Micro `morse_driver` (`GPL-2.0-or-later`)

* **Upstream**: [`MorseMicro/morse_driver`](https://github.com/MorseMicro/morse_driver) (`Copyright 2017-2024 Morse Micro`, `GPL-2.0-or-later`).
* **Affected files**:
  * [`src/morse_usb_proto.h`](src/morse_usb_proto.h), [`src/morse_usb_proto.c`](src/morse_usb_proto.c), [`src/usb_descriptors.c`](src/usb_descriptors.c): USB protocol state machine, VID/PID (`0x325b:0x6100`), endpoints, 12-byte command framing, and 16 KiB max transfer size derived from `morse_driver/usb.c`.
  * [`src/sdio_morse.h`](src/sdio_morse.h), [`src/sdio_morse.c`](src/sdio_morse.c): MM6108 SDIO Func1/Func2 64 KiB address windowing, digital reset (`0x10054050` = `0x0000DEAD`), `bus_double_read` workaround, and `MM_WAKE`/`MM_BUSY` powersave handling derived from `morse_driver/sdio.c`.

### `ch32fun` Submodule (`MIT`)

* **Upstream**: [`cnlohr/ch32fun`](https://github.com/cnlohr/ch32fun) at [`third_party/ch32fun`](third_party/ch32fun) (`MIT` license; `Copyright (c) 2023-2024 CNLohr <lohr85@gmail.com>, et. al.`, `Copyright (c) 2021 Nanjing Qinheng Microelectronics Co., Ltd.`, `Copyright (c) 2023-2024 E. Brombaugh`, `Copyright (c) 2023-2024 A. Mandera`, `Copyright (c) 2005-2020 Rich Felker, et al.`, `Copyright (c) 2013,2014 Michal Ludvig <michal@logix.cz>`).
* **Affected files**:
  * [`src/startup_ch32v305.c`](src/startup_ch32v305.c): `MIT`-licensed startup and PFIC vector table adapted from `ch32fun/ch32fun.c` (keeping `INTSYSCR` HPE disabled for standard GCC `__attribute__((interrupt))` ISRs).
  * [`src/funconfig.h`](src/funconfig.h) and [`src/ch32v30x.h`](src/ch32v30x.h): Compatibility wrapper over `ch32fun.h` / `ch32v30xhw.h` (including TinyUSB's `<ch32v30x.h>` dependency and WCH `SDIO_DCTRL2` offset macro).
  * [`src/board.c`](src/board.c) and [`src/sdio_hal.c`](src/sdio_hal.c) implement register-level initialization directly against the CH32V30x Reference Manual (`CH32FV2x_V3xRM.PDF`) rather than copying WCH StdPeriph HAL C code.

### `tinyusb` Submodule (`MIT`)

* **Upstream**: [`hathach/tinyusb`](https://github.com/hathach/tinyusb) at [`third_party/tinyusb`](third_party/tinyusb) (`MIT` license, `Copyright (c) 2012-2026 Ha Thach (tinyusb.org)` and contributors; `dcd_wch_usbhs_v1.c` `Copyright (c) 2022 Greg Davill, 2023 Denis Krasutski, 2022 Ha Thach`).
* `Makefile` compiles and links TinyUSB from `third_party/tinyusb`.

### Other non-vendored build & test dependencies

* Optional UML end-to-end tests (`make test-uml`): build against sibling `../linux` (`GPL-2.0`) and `../morse_driver` (`GPL-2.0-or-later`) without vendoring them.
