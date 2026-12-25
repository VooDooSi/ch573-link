# Boot stub, part of the firmware (common/stub.S).
all : main.bin

TARGET := main
TARGET_MCU := CH573
ADDITIONAL_C_FILES := ../common/flash.c
EXTRA_CFLAGS := -I../common

include ../ch32fun/ch32fun/ch32fun.mk

clean : cv_clean

.PHONY : all clean
