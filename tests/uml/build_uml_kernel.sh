#!/usr/bin/env bash
set -euo pipefail

if [ "$#" -lt 3 ]; then
	echo "Usage: $0 <linux_dir> <morse_driver_dir> <kbuild_dir>" >&2
	exit 1
fi

SCRIPT_PATH="$(readlink -f "$0")"
LINUX_DIR="$(readlink -f "$1")"
MORSE_DIR="$(readlink -f "$2")"
KBUILD_DIR="$3"
mkdir -p "$KBUILD_DIR"
KBUILD_ABS="$(readlink -f "$KBUILD_DIR")"

if [ ! -d "$LINUX_DIR/arch/um" ]; then
	echo "Error: LINUX_DIR '$LINUX_DIR' does not appear to be a Linux kernel source tree" >&2
	exit 1
fi
if [ ! -f "$MORSE_DIR/Makefile" ] || [ ! -f "$MORSE_DIR/usb.c" ]; then
	echo "Error: MORSE_DIR '$MORSE_DIR' does not appear to be morse_driver" >&2
	exit 1
fi

if [ "${FORCE:-0}" != "1" ] && [ -x "$KBUILD_ABS/linux" ] && [ -f "$KBUILD_ABS/morse.ko" ] && \
   [ "$KBUILD_ABS/linux" -nt "$SCRIPT_PATH" ] && [ "$KBUILD_ABS/morse.ko" -nt "$MORSE_DIR/usb.c" ]; then
	echo "UML kernel & morse.ko up-to-date: $KBUILD_ABS/linux"
	exit 0
fi

if [ "${FORCE:-0}" != "1" ] && [ -x "$KBUILD_ABS/linux" ] && [ -f "$KBUILD_ABS/Module.symvers" ] && \
   [ -f "$KBUILD_ABS/.config" ] && grep -q "^CONFIG_LEDS_CLASS=y$" "$KBUILD_ABS/.config" && \
   grep -q "^CONFIG_CRC7=y$" "$KBUILD_ABS/.config"; then
	echo "UML kernel up-to-date: $KBUILD_ABS/linux"
else
	if [ "${FORCE:-0}" = "1" ] || [ ! -f "$KBUILD_ABS/.config" ]; then
		echo "Configuring minimal UML kernel in $KBUILD_ABS ..."
		make -C "$LINUX_DIR" O="$KBUILD_ABS" ARCH=um defconfig
	fi

	"$LINUX_DIR/scripts/config" --file "$KBUILD_ABS/.config" \
		--enable MODULES \
		--enable MODULE_UNLOAD \
		--disable DEBUG_INFO \
		--disable DEBUG_INFO_DWARF_TOOLCHAIN_DEFAULT \
		--enable DEBUG_INFO_NONE \
		--disable EXT4_FS \
		--disable ISO9660_FS \
		--disable SOUND \
		--disable UML_SOUND \
		--disable BLK_DEV_UBD \
		--disable XTERM_CHAN \
		--disable PORT_CHAN \
		--disable QUOTA \
		--enable BLK_DEV_INITRD \
		--set-str INITRAMFS_SOURCE "" \
		--enable DEVTMPFS \
		--enable DEVTMPFS_MOUNT \
		--enable PROC_FS \
		--enable SYSFS \
		--enable TMPFS \
		--enable BINFMT_ELF \
		--enable PRINTK \
		--enable FW_LOADER \
		--enable WANT_DEV_COREDUMP \
		--enable DEV_COREDUMP \
		--enable NEW_LEDS \
		--enable LEDS_CLASS \
		--enable WLAN_VENDOR_MORSEMICRO \
		--enable MM81X_USB \
		--enable TTY \
		--enable STDIO_CONSOLE \
		--enable FD_CHAN \
		--enable NULL_CHAN \
		--enable EXPERT \
		--disable NO_IOMEM \
		--enable NET \
		--enable UNIX \
		--enable INET \
		--enable WIRELESS \
		--enable CFG80211 \
		--enable MAC80211 \
		--enable WLAN \
		--enable USB_SUPPORT \
		--enable USB \
		--enable USBIP_CORE \
		--enable USBIP_VHCI_HCD \
		--enable PM

	make -C "$LINUX_DIR" O="$KBUILD_ABS" ARCH=um olddefconfig

	for sym in \
		CONFIG_MODULES \
		CONFIG_MODULE_UNLOAD \
		CONFIG_HAS_IOMEM \
		CONFIG_LEDS_CLASS \
		CONFIG_CRC7 \
		CONFIG_USB \
		CONFIG_USBIP_CORE \
		CONFIG_USBIP_VHCI_HCD \
		CONFIG_CFG80211 \
		CONFIG_MAC80211 \
		CONFIG_FW_LOADER; do
		if ! grep -q "^${sym}=y$" "$KBUILD_ABS/.config"; then
			echo "Error: required kernel config symbol ${sym}=y not enabled in $KBUILD_ABS/.config" >&2
			grep -E "^#? ?${sym}" "$KBUILD_ABS/.config" >&2 || true
			exit 1
		fi
	done

	echo "Building UML kernel (ARCH=um) ..."
	make -C "$LINUX_DIR" O="$KBUILD_ABS" ARCH=um -j"$(nproc)" linux modules
fi

echo "Building out-of-tree morse.ko against UML kernel ..."
MORSE_TMP="$(mktemp -d "${KBUILD_ABS}/morse_build.XXXXXX")"
trap 'rm -rf "$MORSE_TMP"' EXIT
cp -a "$MORSE_DIR"/. "$MORSE_TMP"/
make -C "$MORSE_TMP" clean >/dev/null 2>&1 || true

make -C "$KBUILD_ABS" M="$MORSE_TMP" ARCH=um -j"$(nproc)" \
	KERNEL_SRC="$LINUX_DIR" \
	KCFLAGS="-include linux/umh.h" \
	CONFIG_WLAN_VENDOR_MORSE=m \
	CONFIG_MORSE_SDIO=n \
	CONFIG_MORSE_SPI=n \
	CONFIG_MORSE_USB=y \
	CONFIG_MORSE_VENDOR_COMMAND=y \
	CONFIG_MORSE_ENABLE_TEST_MODES=y \
	CONFIG_DISABLE_MORSE_FULLMAC=y \
	MORSE_VERSION='"0-uml_test"' \
	modules

cp "$MORSE_TMP/morse.ko" "$KBUILD_ABS/morse.ko"
echo "Built UML kernel: $KBUILD_ABS/linux and $KBUILD_ABS/morse.ko"
