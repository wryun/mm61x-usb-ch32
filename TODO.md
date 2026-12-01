# Hardware Bring-Up & Verification TODO

Pre-hardware compilation (`riscv64-unknown-elf-gcc`), mocked host unit tests (`make test`), and User-Mode Linux kernel-in-the-loop end-to-end tests (`make test-uml` against real `morse.ko`) are passing. Remaining verification once the **nanoCH32V305** board arrives:

## 1. Flashing & Host Driver Prep
- [ ] Install [`wchisp`](https://github.com/ch32-rs/wchisp) (for USB1 `J3` ROM ISP flashing via `make flash-isp`) or build `../ch32fun/minichlink` (for SWD flashing via `WCH-Link` on `PA13`/`PA14` using `make flash-swd`).
- [ ] Build and install `morse.ko` from `../morse_driver` with `CONFIG_MORSE_USB=y` (including the `0x325b:0x6100` MM6108 USB ID entry in `morse_driver/usb.c`) and ensure real MM6108 firmware (`mm6108.bin`) and matching board BCF (`bcf_*.bin`) from `../morse-firmware` are installed in `/lib/firmware/morse/`.

## 2. Board Bring-Up & USB High-Speed Enumeration (No MM6108 Attached)
- [ ] Flash `build/ch32-usb-morse.bin` (default `24 MHz` SDIO, `DEBUG_UART=1`) to the `nanoCH32V305`.
- [ ] Connect `J1` (USB2) to a Linux host (do not connect `J1` and `J3` to separate hosts simultaneously unless VBUS is isolated, as both USB-C VBUS rails are tied together on the PCB).
- [ ] Capture `USART1` (`PA9`, 115200 8N1) boot log and confirm whether this CH32V305 silicon lot supports `SDIO DCTRL2 RANDOM_LEN_EN` natively or falls back to `OP=1` power-of-2 splitting (and optionally check the 6th-from-last lot code character on the package).
- [ ] Verify `lsusb -v -d 325b:6100` shows **High-Speed (480 Mbps)**, `bmAttributes` with **Remote Wakeup**, `EP1 IN (Interrupt 8B, bInterval=4)`, `EP2 OUT (Bulk 512B)`, and `EP2 IN (Bulk 512B)`.
- [ ] Verify `PA3` status LED behavior on USB enumeration and probe `PB0` (`RESET_N`, open-drain) and `PB1` (`MM_WAKE`, push-pull) on boot and `usbreset 325b:6100` to confirm expected idle states.

## 3. MM6108 Wiring & Power
- [ ] Wire a 3.3V-strapped MM6108 module powered from a dedicated 3.3V supply (common `GND` with `nanoCH32V305`; do not draw Wi-Fi HaLow TX peaks from the onboard `ME6211C33M5G` LDO) to:
  - SDIO: `PC8`–`PC11` (`SD_D0`–`SD_D3`), `PC12` (`SD_CLK`), `PD2` (`SD_CMD`)
  - Control GPIOs: `PB0` (`RESET_N`), `PB1` (`MM_WAKE`), `PB10` (`MM_BUSY` — rebuild with `make BUSY_LOW=1` if your module's `BUSY` pin is active-LOW)
- [ ] Keep SDIO wires short with a solid ground return (especially before enabling `48 MHz` `SDIO_HS=1`).

## 4. Bus Test & Normal `morse.ko` Bring-Up (`24 MHz`, Powersave Off)
- [ ] Load `morse.ko` with `test_mode=5` (`modprobe morse test_mode=5`) and verify `morse_bus_test` passes all block/bulk read and write sizes over USB HS with zero errors.
- [ ] Reload `morse.ko` with powersave disabled first (`enable_ps=0`) and verify via `dmesg` and the `PA9` UART log:
  - MM6108 chip ID (`0x10054d20`) detection, SDIO 4-bit `24 MHz` setup, and real `mm6108.bin` + `bcf_*.bin` download.
  - `0xDEAD` digital reset snooping and post-reset SDIO re-initialization.
  - `pagesets_init`, `INT1` IRQ delivery over `EP1 IN`, and `wlan0` / `morse` interface registration.
- [ ] Test basic Wi-Fi HaLow bring-up (`iw`, scan/association, `ping`/`iperf3`) and stress-test `rmmod morse && modprobe morse` plus `usbreset 325b:6100`.

## 5. Powersave (`MM_WAKE` / `MM_BUSY`) & USB Remote Wakeup
- [ ] Reload `morse.ko` with powersave enabled (default `enable_ps=1`) and enable USB autosuspend on the `325b:6100` device (`power/control = auto`).
- [ ] Scope/log `PB1` (`MM_WAKE`), `PB10` (`MM_BUSY`), and `PC12` (`SD_CLK`) across USB suspend/resume:
  - Confirm `SD_CLK` gates off and `MM_WAKE` drives LOW on USB suspend, and `MM_WAKE` drives HIGH + waits for `MM_BUSY` before resuming SDIO traffic on host wake.
  - Confirm an incoming MM6108 wake event (`MM_BUSY` assertion while suspended) triggers USB remote wakeup (`tud_remote_wakeup()`) and wakes the host driver cleanly without dropped packets or lockups.

## 6. High-Speed SDIO (`48 MHz`) & Performance Tuning
- [ ] Rebuild with `make SDIO_HS=1` (and optionally `DEBUG_UART=0` and your preferred `LED_PRESET`), re-flash, and validate stability at `48 MHz` over actual board wiring (`test_mode=5` and sustained `iperf3`).
- [ ] Measure real-world throughput and CPU/USB latency; if throughput above the current store-and-forward path (`4 KiB` chunks / `512 B` SDIO blocks) is needed later, consider ping-pong DMA streaming and validate `SDIO_CLKCR.HWFC_EN` on real silicon.
