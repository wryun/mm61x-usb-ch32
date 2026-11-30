/*
 * TinyUSB device configuration for CH32V305RBT6 USBHS (High-Speed).
 */

#ifndef TUSB_CONFIG_H_
#define TUSB_CONFIG_H_

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CFG_TUSB_MCU
#define CFG_TUSB_MCU OPT_MCU_CH32V307
#endif

#define CFG_TUSB_OS               OPT_OS_NONE
#define CFG_TUSB_DEBUG            0

#define CFG_TUD_ENABLED           1
#define CFG_TUD_WCH_USBIP_USBHS   1
#define CFG_TUD_WCH_USBIP_USBFS   0
#define CFG_TUSB_RHPORT0_MODE     (OPT_MODE_DEVICE | OPT_MODE_HIGH_SPEED)
#define BOARD_TUD_RHPORT          0
#define BOARD_TUD_MAX_SPEED       OPT_MODE_HIGH_SPEED

#define CFG_TUD_ENDPOINT0_SIZE    64
#define CFG_TUD_INTERFACE_MAX     1
#define CFG_TUD_ENDPPOINT_MAX     8

#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN        __attribute__((aligned(4)))

/* All built-in class drivers disabled; Morse USB uses a custom usbd_class_driver_t. */
#define CFG_TUD_CDC               0
#define CFG_TUD_MSC               0
#define CFG_TUD_HID               0
#define CFG_TUD_MIDI              0
#define CFG_TUD_VENDOR            0
#define CFG_TUD_AUDIO             0
#define CFG_TUD_VIDEO             0
#define CFG_TUD_BTH               0
#define CFG_TUD_DFU               0
#define CFG_TUD_DFU_RUNTIME       0
#define CFG_TUD_ECM_RNDIS         0
#define CFG_TUD_NCM               0
#define CFG_TUD_USBTMC            0

#ifdef __cplusplus
}
#endif

#endif /* TUSB_CONFIG_H_ */
