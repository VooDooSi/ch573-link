// HID descriptors from https://github.com/cnlohr/ch570funprog (MIT, Copyright (c) 2026 cnlohr)
#ifndef _USB_CONFIG_H
#define _USB_CONFIG_H

#include "funconfig.h"
#include "ch32fun.h"

#define FUSB_BUFFERS_NUMBER   2 // Number of EP buffers (one for EP0, one per each IN/OUT, two for double)

#define FUSB_EP1_MODE         USBFS_EP_MODE_TX // TX (IN)
#define USB_EP_TX             1
#define FUSB_SUPPORTS_SLEEP   0
#define FUSB_IO_PROFILE       0

#define FUSB_HID_INTERFACES   1
#define FUSB_CURSED_TURBO_DMA 0 // Hacky, but seems fine, shaves 2.5us off filling 64-byte buffers.
#define FUSB_HID_USER_REPORTS 1
#define FUSB_IO_PROFILE       0
#define FUSB_USE_HPE          FUNCONF_ENABLE_HPE
#define FUSB_USER_HANDLERS    0
#define FUSB_USE_DMA7_COPY    0
#define FUSB_VDD_5V           FUNCONF_USE_5V_VDD
#define FUSB_FROM_RAM         0

#include "usb_defines.h"

// minichlink finds the programmer by this VID:PID (CH570 funprog, same protocol)
#define FUSB_USB_VID 0x1209
#define FUSB_USB_PID 0x570f
#define FUSB_USB_REV 0x0007
#define FUSB_STR_MANUFACTURER u"ch32fun"
// The serial number is 573- or 573D- (dongle) and the end of the factory address: usb_start(). The scripts and minichlink -l
// choose a module by it.
#define FUSB_STR_PRODUCT      u"ch573 programmer"
#define FUSB_STR_PRODUCT_DONGLE u"ch573 programmer dongle"

//Taken from http://www.usbmadesimple.co.uk/ums_ms_desc_dev.htm
static const uint8_t device_descriptor[] = {
	18, //bLength - Length of this descriptor
	1,  //bDescriptorType - Type (Device)
	0x01, 0x01, //bcdUSB - The highest USB spec version this device supports (USB1.1)
	0x03, //bDeviceClass - Device Class
	0x00, //bDeviceSubClass - Device Subclass (Subclass = 0 = "None")
	0x00, //bDeviceProtocol - Device Protocol  (00 = use config descriptor)
	64, //bMaxPacketSize - Max packet size for EP0
	(uint8_t)(FUSB_USB_VID), (uint8_t)(FUSB_USB_VID >> 8), //idVendor - ID Vendor
	(uint8_t)(FUSB_USB_PID), (uint8_t)(FUSB_USB_PID >> 8), //idProduct - ID Product
	(uint8_t)(FUSB_USB_REV), (uint8_t)(FUSB_USB_REV >> 8), //bcdDevice - Device Release Number
	1, //iManufacturer - Index of Manufacturer string
	2, //iProduct - Index of Product string
	3, //iSerialNumber - Index of Serial string
	1, //bNumConfigurations - Max number of configurations (if more then 1, you can switch between them)
};


// The feature reports minichlink uses. Windows rejects fields over 32 bits and a mix of reports with and without an id.
static const uint8_t HIDAPIRepDesc[ ] =
{
	HID_USAGE_PAGE ( 0xff ), // Vendor-defined page.
	HID_USAGE      ( 0x00 ),
	HID_REPORT_SIZE ( 8 ),
	HID_COLLECTION ( HID_COLLECTION_APPLICATION ),
		HID_REPORT_COUNT   ( 7 ),
		HID_REPORT_ID      ( 0xaa )
		HID_USAGE          ( 0x01 ),
		HID_FEATURE        ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
		HID_REPORT_COUNT   ( 63 ),
		HID_REPORT_ID      ( 0xab )
		HID_USAGE          ( 0x01 ),
		HID_FEATURE        ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
		HID_REPORT_COUNT   ( 78 ),
		HID_REPORT_ID      ( 0xad )
		HID_USAGE          ( 0x01 ),
		HID_FEATURE        ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
		HID_REPORT_COUNT   ( 127 ),
		HID_REPORT_ID      ( 0xac )
		HID_USAGE          ( 0x01 ),
		HID_FEATURE        ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
		HID_REPORT_COUNT_N ( 263, 2 ),
		HID_REPORT_ID      ( 0xae )
		HID_USAGE          ( 0x01 ),
		HID_FEATURE        ( HID_DATA | HID_VARIABLE | HID_ABSOLUTE ),
	HID_COLLECTION_END,
};

/* Configuration Descriptor Set */
static const uint8_t config_descriptor[ ] =
{
    /* Configuration Descriptor */
    0x09,                                                   // bLength
    0x02,                                                   // bDescriptorType
    0x22, 0x00,                                             // wTotalLength
    0x01,                                                   // bNumInterfaces (1)
    0x01,                                                   // bConfigurationValue
    0x00,                                                   // iConfiguration
    0xA0,                                                   // bmAttributes: Bus Powered; Remote Wakeup
    0x32,                                                   // MaxPower: 100mA

    /* Interface Descriptor (HIDAPI) */
    0x09,                                                   // bLength
    0x04,                                                   // bDescriptorType
    0x00,                                                   // bInterfaceNumber
    0x00,                                                   // bAlternateSetting
    0x01,                                                   // bNumEndpoints
    0x03,                                                   // bInterfaceClass
    0x00,                                                   // bInterfaceSubClass
    0xff,                                                   // bInterfaceProtocol: Other
    0x00,                                                   // iInterface

    /* HID Descriptor (HIDAPI) */
    0x09,                                                   // bLength
    0x21,                                                   // bDescriptorType
    0x10, 0x01,                                             // bcdHID
    0x00,                                                   // bCountryCode
    0x01,                                                   // bNumDescriptors
    0x22,                                                   // bDescriptorType
    sizeof(HIDAPIRepDesc), 0x00,                            // wDescriptorLength

    /* Endpoint Descriptor (HIDAPI) */
    0x07,                                                   // bLength
    0x05,                                                   // bDescriptorType
    0x81,                                                   // bEndpointAddress: IN Endpoint 1
    0x03,                                                   // bmAttributes
    0x08, 0x00,                                             // wMaxPacketSize
    0xff,                                                   // bInterval: 255mS
};

struct usb_string_descriptor_struct {
	uint8_t bLength;
	uint8_t bDescriptorType;
	uint16_t wString[];
};
const static struct usb_string_descriptor_struct string0 __attribute__((section(".rodata"))) = {
	4,
	3,
	{0x0409}
};
const static struct usb_string_descriptor_struct string1 __attribute__((section(".rodata")))  = {
	sizeof(FUSB_STR_MANUFACTURER),
	3,
	FUSB_STR_MANUFACTURER
};
const static struct usb_string_descriptor_struct string2 __attribute__((section(".rodata")))  = {
	sizeof(FUSB_STR_PRODUCT),
	3,
	FUSB_STR_PRODUCT
};
const static struct usb_string_descriptor_struct string2_dongle __attribute__((section(".rodata")))  = {
	sizeof(FUSB_STR_PRODUCT_DONGLE),
	3,
	FUSB_STR_PRODUCT_DONGLE
};
extern struct usb_serial { uint8_t len, type; uint16_t text[11]; } usb_serial;

// This table defines which descriptor data is sent for each specific
// request from the host (in wValue and wIndex).
const static struct descriptor_list_struct {
	uint32_t	lIndexValue;
	const uint8_t	*addr;
	uint8_t		length;
} descriptor_lists[2][8] = {
#define DESCRIPTORS( product, serial_len ) { \
	{0x00000100, device_descriptor, sizeof(device_descriptor)}, \
	{0x00000200, config_descriptor, sizeof(config_descriptor)}, \
	/* interface number // 2200 for hid descriptors. */ \
	{0x00002200, HIDAPIRepDesc, sizeof(HIDAPIRepDesc)}, \
	{0x00002100, config_descriptor + 18, 9 }, /* Not sure why, this seems to be useful for Windows + Android. */ \
	{0x00000300, (const uint8_t *)&string0, 4}, \
	{0x04090301, (const uint8_t *)&string1, string1.bLength}, \
	{0x04090302, (const uint8_t *)&product, product.bLength}, \
	{0x04090303, (const uint8_t *)&usb_serial, 2 + 2 * serial_len} }
	DESCRIPTORS( string2, 10 ),
	DESCRIPTORS( string2_dongle, 11 )
};
extern int settings_dongle; // settings.h; set before USB starts
#define descriptor_list descriptor_lists[settings_dongle]
#define DESCRIPTOR_LIST_ENTRIES 8


#endif

