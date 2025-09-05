BUILD_DIR    ?= ./build
OBJ_DIR      ?= $(BUILD_DIR)/.obj
MODULE_DIR   ?= $(BUILD_DIR)/Modules
LEL_DIR      := $(patsubst %/,%,$(dir $(abspath $(lastword $(MAKEFILE_LIST)))))
LEL_SRC_DIR  := $(LEL_DIR)/src
LEL_MISC_DIR := $(LEL_DIR)/misc

# Build type (debug or release)
BUILD_TYPE ?= debug

ifneq ($(BUILD_TYPE),debug)
	BUILD_TYPE := release
endif

$(info build type: $(BUILD_TYPE))

# Common compiler flags for all configurations
CFLAGS := -g \
          -Wall \
          -Wextra \
          -Wfloat-conversion \
          -Wimplicit-float-conversion \
          -Wint-conversion \
          -Wimplicit-int-conversion \
          -Wsign-conversion \
          -pedantic \
          -fvisibility=hidden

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
LEL_SOURCES   := $(MAKEFILE_LIST) $(shell find $(LEL_SRC_DIR)/lel -name '*.h' -or -name '*.c' -or -name '*.m')
LAUNCHER_NAME ?= Lel
INIT_CFG_FILE ?= $(LEL_MISC_DIR)/init_$(TARGET).cfg

# Targets
LAUNCHER          := $(BUILD_DIR)/$(LAUNCHER_NAME)
INIT_CFG          := $(BUILD_DIR)/init.cfg
ALL_DEPS          := $(LAUNCHER) $(INIT_CFG)

TESTAPP           := $(MODULE_DIR)/app_test$(MODULE_EXT)
METAL_RENDERER    := $(MODULE_DIR)/render_metal$(MODULE_EXT)
OPENGL15_RENDERER := $(MODULE_DIR)/render_opengl_1.5$(MODULE_EXT)
MODULES           += $(METAL_RENDERER) ${OPENGL15_RENDERER}

ifeq ($(BUILD_TESTAPP),yes)
	MODULES += $(TESTAPP)
endif

ifeq ($(TARGET),macos)
	LAUNCHER_SRC = $(LEL_SRC_DIR)/launcher_macos.m $(LEL_SRC_DIR)/lel/memory.c $(LEL_SRC_DIR)/lel/string.c $(LEL_SRC_DIR)/lel/os.c $(LEL_SRC_DIR)/lel/input.c
	LAUNCHER_CFLAGS += -framework Cocoa -framework Carbon -framework GameController -ldl
	LAUNCHER_BUNDLE := $(BUILD_DIR)/$(LAUNCHER_NAME).app
	ALL_DEPS += $(LAUNCHER_BUNDLE) $(METAL_RENDERER)
	MODULE_CFLAGS += -bundle
else ifeq ($(TARGET),linux)
	LAUNCHER_SRC = $(LEL_SRC_DIR)/launcher_linux.c
	MODULE_CFLAGS += --shared
endif

LAUNCHER_ICON ?= $(LEL_MISC_DIR)/launcher_res/Lel.icns

ALL_DEPS += $(MODULES)

# Rules

.PHONY: all
all: $(ALL_DEPS)

$(LAUNCHER): $(LEL_SOURCES) $(LAUNCHER_SRC)
	echo creating $@
	mkdir -p $(BUILD_DIR)/
	$(CC) $(LAUNCHER_SRC) $(CFLAGS) $(LAUNCHER_CFLAGS) -o $@
	if [ $(BUILD_TYPE) = release ]; then strip -S $@; fi

$(INIT_CFG): $(INIT_CFG_FILE)
	mkdir -p $(BUILD_DIR)/
	cp $(INIT_CFG_FILE) $@

$(LAUNCHER_BUNDLE): $(LAUNCHER) $(LEL_MISC_DIR)/launcher_res/Info.plist $(MODULES) $(BUNDLE_DEPS)
	echo creating $@
	cp $(LEL_MISC_DIR)/launcher_res/Info.plist $(BUILD_DIR)/
	$(LEL_MISC_DIR)/patch_plist.sh -a $(LAUNCHER_NAME) -d "Lel Launcher" -e $(LAUNCHER_NAME) -i $(basename $(notdir $(LAUNCHER_ICON))) -v "0.1.0" "$(BUILD_DIR)/Info.plist"
	$(LEL_MISC_DIR)/create_bundle.sh -b APP -i $(BUILD_DIR)/Info.plist -e $(LAUNCHER) -e $(LAUNCHER).dSYM $(foreach str,$(BUNDLE_RES),-r $(str)) -r $(LAUNCHER_ICON) -r $(INIT_CFG) -p $(MODULE_DIR)/ "$(BUILD_DIR)/$(LAUNCHER_NAME)"
	rm $(BUILD_DIR)/Info.plist

$(TESTAPP): $(LEL_SRC_DIR)/app_test.c $(LEL_SOURCES)
	echo creating $@
	mkdir -p $(dir $@)
	rm -rf $(dir $@)/$(basename $@).dSYM
	$(CC) $(LEL_SRC_DIR)/app_test.c $(MODULE_CFLAGS) -o $@
	if [ $(BUILD_TYPE) = release ]; then strip -S $@; fi

$(METAL_RENDERER): $(LEL_SRC_DIR)/render_metal.m $(LEL_SOURCES)
	echo creating $@
	mkdir -p $(dir $@)
	rm -rf $(dir $@)/$(basename $@).dSYM
	$(CC) $(LEL_SRC_DIR)/render_metal.m $(MODULE_CFLAGS) -o $@ -framework Metal -framework QuartzCore
	if [ $(BUILD_TYPE) = release ]; then strip -S $@; fi

$(OPENGL15_RENDERER): $(LEL_SRC_DIR)/render_opengl_1.5.h $(LEL_SRC_DIR)/render_opengl_1.5.c $(LEL_SRC_DIR)/render_opengl_1.5_macos.m $(LEL_SOURCES)
	echo creating $@
	mkdir -p $(dir $@)
	rm -rf $(dir $@)/$(basename $@).dSYM
	$(CC) $(LEL_SRC_DIR)/render_opengl_1.5_macos.m $(MODULE_CFLAGS) -o $@ -framework AppKit
	if [ $(BUILD_TYPE) = release ]; then strip -S $@; fi

.PHONY: clean
clean:
	echo cleaning build directory
	rm -rf $(BUILD_DIR)
