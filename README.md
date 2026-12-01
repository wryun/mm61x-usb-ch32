# ch32-usb-morse

USB to SDIO bridge for MM6108 using a CH32V305RBT6 (with specific guidance for **nanoCH32V305**).

This works by emulating the **Morse Micro USB protocol** so morse_driver can interact with
an **MM6108** the same way it interacts with an **MM8108**.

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

Requires `riscv64-unknown-elf-gcc`, `make`, `/usr/include/newlib`, and sibling `../tinyusb`:

```sh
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
