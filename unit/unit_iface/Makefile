# -*- Mode: makefile-gmake -*-

EXE = unit_iface
PLUGIN_SRC = mtk_radio_ext_hidl.c
COMMON_SRC =

include ../common/Makefile

# The HIDL tables' code also calls into libgbinder, which this one doesn't fake
LIBS += $(shell pkg-config --libs libgbinder)
