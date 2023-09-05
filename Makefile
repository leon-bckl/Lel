BUILD_DIR ?= ./build
TMP_DIR ?= $(BUILD_DIR)/.tmp
MODULE_DIR ?= $(BUILD_DIR)/Modules
LEL_DIR := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
SRC_DIR := $(LEL_DIR)src
MISC_DIR := $(LEL_DIR)misc

# Build type (debug or release)
BUILD_TYPE ?= debug

ifneq ($(BUILD_TYPE),debug)
	BUILD_TYPE := release
endif

# Common compiler flags for all configurations
CFLAGS := -g -Wall -Wextra -pedantic -fvisibility=hidden

ARCH := $(shell uname -m)
HOST := $(shell uname -s)

# Platform detection
ifeq ($(HOST),Darwin)
	CFLAGS += -fobjc-arc
	TARGET ?= macos
	MODULE_EXT = .dylib

	ifeq ($(TARGET),ios)
		$(error iOS is not supported yet)
	else ifneq ($(TARGET),macos)
		$(error unsupported target platform: "$(TARGET)")
	endif
else ifeq ($(HOST),Linux)
	CFLAGS += -fPIC
	TARGET ?= linux
	MODULE_EXT = .so

	ifneq ($(TARGET),linux)
		$(error Unsupported target platform: "$(TARGET)")
	endif
else
	$(error Unsupported host platform: "$(HOST)")
endif

$(info build type: $(BUILD_TYPE))
$(info target platform: $(TARGET))

ifeq ($(BUILD_TYPE),release)
	CFLAGS += -O3 -DNDEBUG

	ifeq ($(TARGET),macos)
		CFLAGS += -arch x86_64 -arch arm64
	endif
else
	CFLAGS += -O0 -DDEBUG=1 -fno-omit-frame-pointer -fsanitize=undefined -fsanitize=address
endif

MODULE_CFLAGS := $(CFLAGS)

# Source files
SRCS := $(MAKEFILE_LIST) $(shell find $(SRC_DIR)/lel -name '*.h' -or -name '*.c' -or -name '*.m')
LAUNCHER_NAME ?= Lel

# Targets
LAUNCHER := $(BUILD_DIR)/$(LAUNCHER_NAME)
TESTAPP := $(MODULE_DIR)/app_default$(MODULE_EXT)
METAL_RENDERER := $(MODULE_DIR)/render_metal$(MODULE_EXT)
OPENGL15_RENDERER := $(MODULE_DIR)/render_opengl_1.5$(MODULE_EXT)
ALL_DEPS := $(LAUNCHER)
MODULES += $(METAL_RENDERER) ${OPENGL15_RENDERER}

ifeq ($(BUILD_TESTAPP),yes)
	MODULES += $(TESTAPP)
endif

APP_MODULE_NAME ?= default

ifeq ($(TARGET),macos)
	LAUNCHER_SRC = $(SRC_DIR)/launcher_macos.m $(SRC_DIR)/lel/string.c $(SRC_DIR)/lel/platform.c
	LAUNCHER_CFLAGS += -framework Cocoa -framework Carbon -framework GameController -ldl -DAPP_MODULE_NAME=$(APP_MODULE_NAME)
	LAUNCHER_BUNDLE := $(BUILD_DIR)/$(LAUNCHER_NAME).app
	ALL_DEPS += $(LAUNCHER_BUNDLE) $(METAL_RENDERER)
	MODULE_CFLAGS += -bundle
else ifeq ($(TARGET),linux)
	LAUNCHER_SRC = $(SRC_DIR)/launcher_linux.c
	MODULE_CFLAGS += --shared
endif

LAUNCHER_ICON ?= $(MISC_DIR)/launcher_res/Lel.icns

ALL_DEPS += $(MODULES)

# Rules

.PHONY: all
all: $(ALL_DEPS)

$(LAUNCHER): $(SRCS) $(LAUNCHER_SRC)
	echo creating $@
	mkdir -p $(BUILD_DIR)
	$(CC) $(LAUNCHER_SRC) $(CFLAGS) $(LAUNCHER_CFLAGS) -o $@
	if [ $(BUILD_TYPE) = release ]; then strip -S $@; fi

$(LAUNCHER_BUNDLE): $(LAUNCHER) $(MISC_DIR)/launcher_res/Info.plist $(MODULES)
	echo creating $@
	cp $(MISC_DIR)/launcher_res/Info.plist $(BUILD_DIR)
	$(MISC_DIR)/patch_plist.sh -a $(LAUNCHER_NAME) -d "Lel Launcher" -e $(LAUNCHER_NAME) -i $(basename $(notdir $(LAUNCHER_ICON))) -v "0.1.0" "$(BUILD_DIR)/Info.plist"
	$(MISC_DIR)/create_bundle.sh -b APP -i $(BUILD_DIR)/Info.plist -e $(LAUNCHER) -e $(LAUNCHER).dSYM -r $(LAUNCHER_ICON) -p $(MODULE_DIR) "$(BUILD_DIR)/$(LAUNCHER_NAME)"
	rm $(BUILD_DIR)/Info.plist

$(TESTAPP): $(SRC_DIR)/app_test.c $(SRCS)
	echo creating $@
	mkdir -p $(dir $@)
	rm -rf $(dir $@)/$(basename $@).dSYM
	$(CC) $(SRC_DIR)/app_test.c $(MODULE_CFLAGS) -o $@
	if [ $(BUILD_TYPE) = release ]; then strip -S $@; fi

$(METAL_RENDERER): $(SRC_DIR)/render_metal.m $(SRCS)
	echo creating $@
	mkdir -p $(dir $@)
	rm -rf $(dir $@)/$(basename $@).dSYM
	$(CC) $(SRC_DIR)/render_metal.m $(MODULE_CFLAGS) -o $@ -framework Metal -framework QuartzCore
	if [ $(BUILD_TYPE) = release ]; then strip -S $@; fi

$(OPENGL15_RENDERER): $(SRC_DIR)/render_opengl_1.5.h $(SRC_DIR)/render_opengl_1.5.c $(SRC_DIR)/render_opengl_1.5_macos.m $(SRCS)
	echo creating $@
	mkdir -p $(dir $@)
	rm -rf $(dir $@)/$(basename $@).dSYM
	$(CC) $(SRC_DIR)/render_opengl_1.5_macos.m $(MODULE_CFLAGS) -o $@ -framework AppKit -framework OpenGL
	if [ $(BUILD_TYPE) = release ]; then strip -S $@; fi

.PHONY: clean
clean:
	echo cleaning build directory
	rm -rf $(BUILD_DIR)
