/*
 * TinyUSB custom class driver bridging USBHS to morse_usb_proto.
 */

#ifndef USB_MORSE_H_
#define USB_MORSE_H_

#include "morse_usb_proto.h"

void usb_morse_bind(morse_usb_proto_t *proto);
const morse_usb_ops_t *usb_morse_ops(void);

#endif /* USB_MORSE_H_ */
