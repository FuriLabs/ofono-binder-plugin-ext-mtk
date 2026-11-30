# -*- Mode: makefile-gmake -*-
#
# The real test makefile defines EXE and PLUGIN_SRC (the sources under test,
# relative to src/), and possibly COMMON_SRC, and includes this one.
#

.PHONY: all clean unitclean debug release test test-banner test-debug test-release valgrind

ifndef EXE
${error EXE not defined}
endif

all: debug release

SRC_DIR = ../../src
COMMON_DIR = ../common
BUILD_DIR = build
DEBUG_DIR = $(BUILD_DIR)/debug
RELEASE_DIR = $(BUILD_DIR)/release

PKGS = ofono ofono-ext libofonobinderpluginext libgbinder-radio libgbinder \
  libglibutil dbus-1 gio-2.0 gobject-2.0 glib-2.0
LINK_PKGS = libofonobinderpluginext libglibutil gio-2.0 gobject-2.0 glib-2.0

CC ?= $(CROSS_COMPILE)gcc
WARNINGS = -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
  -Wno-sign-compare
INCLUDES = -I$(COMMON_DIR) -I$(SRC_DIR) -idirafter ../hardening/stubs
FULL_CFLAGS = -g -fPIC $(CFLAGS) $(WARNINGS) $(INCLUDES) -MMD -MP \
  $(shell pkg-config --cflags $(PKGS))
LIBS = $(shell pkg-config --libs $(LINK_PKGS)) -lpthread

# Prefix for running the tests, e.g. a sysroot's dynamic loader
TEST_RUNNER ?=

SRC = $(EXE).c $(COMMON_SRC) $(PLUGIN_SRC)
DEBUG_OBJS = $(SRC:%.c=$(DEBUG_DIR)/%.o)
RELEASE_OBJS = $(SRC:%.c=$(RELEASE_DIR)/%.o)
DEBUG_EXE = $(DEBUG_DIR)/$(EXE)
RELEASE_EXE = $(RELEASE_DIR)/$(EXE)

vpath %.c . $(COMMON_DIR) $(SRC_DIR)

debug: $(DEBUG_EXE)
release: $(RELEASE_EXE)

$(DEBUG_DIR)/%.o: %.c | $(DEBUG_DIR)
	$(CC) -c $(FULL_CFLAGS) -DDEBUG -MT"$@" -MF"$(@:%.o=%.d)" $< -o $@

$(RELEASE_DIR)/%.o: %.c | $(RELEASE_DIR)
	$(CC) -c $(FULL_CFLAGS) -O2 -MT"$@" -MF"$(@:%.o=%.d)" $< -o $@

$(DEBUG_EXE): $(DEBUG_OBJS)
	$(CC) $(LDFLAGS) $^ $(LIBS) -o $@

$(RELEASE_EXE): $(RELEASE_OBJS)
	$(CC) $(LDFLAGS) $^ $(LIBS) -o $@

$(DEBUG_DIR) $(RELEASE_DIR):
	mkdir -p $@

-include $(DEBUG_OBJS:%.o=%.d) $(RELEASE_OBJS:%.o=%.d)

test-banner:
	@echo "===========" $(EXE) "==========="

test-debug: test-banner debug
	@$(TEST_RUNNER) $(DEBUG_EXE) $(TEST_OPTS)

test-release: test-banner release
	@$(TEST_RUNNER) $(RELEASE_EXE) $(TEST_OPTS)

test: test-release

valgrind: test-banner release
	@G_DEBUG=gc-friendly valgrind --tool=memcheck --leak-check=full \
	  --error-exitcode=99 $(TEST_RUNNER) $(RELEASE_EXE) $(TEST_OPTS)

unitclean clean:
	rm -f *~
	rm -fr $(BUILD_DIR)
