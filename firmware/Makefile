# Firmware of the programmer and of the USB dongle (see ../README.md). `make` only builds, ../flash.ps1 flashes.
all : main.bin

C := ../common
TARGET := main
TARGET_MCU := CH573
ADDITIONAL_C_FILES := ../ch32fun/extralibs/fsusb.c $(C)/usb_link.c ble.c dongle.c ble_central.c pair.c target_write.S $(C)/ble_lib.c $(C)/flash.c $(C)/secure.c $(C)/x25519.c $(C)/settings.c $(C)/ota.c $(C)/stub.S
# ch32fun has no complete BLE stack; this is the closed one of WCH, see ../docs/guide.md, 2.
EXTRA_CFLAGS := -I$(C) -I$(C)/wch_ble
LDFLAGS := $(C)/wch_ble/LIBCH57xBLE.a
LINKER_SCRIPT := $(C)/app.ld
EXTRA_ELF_DEPENDENCIES := ../stub/main.bin $(wildcard *.h $(C)/*.h)

include ../ch32fun/ch32fun/ch32fun.mk

clean : cv_clean

.PHONY : all clean
