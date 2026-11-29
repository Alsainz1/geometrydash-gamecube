# Geometry Dash for GameCube (devkitPPC + libogc).
#   make                     game (.dol) and assets (out/gdgc)
#   make disc                bootable disc image (out/GeometryDashGC.iso)
#   make WII_SD_TEST=1       the Wii SD-card test build
# Optional: EXTERNAL_LEVELS=..., SAVED_SONGS=...
.DEFAULT_GOAL := all
ifeq ($(WII_SD_TEST),1)
include $(DEVKITPPC)/wii_rules
BUILD := build/wii-sd
TARGET := GeometryDash-WiiSD-Test
else
include $(DEVKITPPC)/gamecube_rules
BUILD := build
TARGET := GeometryDashGC
endif

OUTPUT := out
# source/utils/network.c is the online code (curl); compat/network.c replaces it
GAME := $(shell find source/ -name '*.c' ! -name network.c | sort)
SOURCES := $(GAME) $(wildcard compat/*.c) $(wildcard src/*.c) libraries/color.c vendor/cjson/cJSON.c
OBJECTS := $(addprefix $(BUILD)/,$(SOURCES:.c=.o))

CPPFLAGS := -Isrc -Ivendor -Icompat -Icompat/include -Isource -Ilibraries \
            -I$(LIBOGC_INC) $(addsuffix /include,$(addprefix -I,$(PORTLIBS)))
CFLAGS := $(MACHDEP) -O2 -std=gnu11 -Wall -Wno-unused-variable -Wno-unused-function \
          -Wno-unused-but-set-variable -ffunction-sections -fdata-sections
WRAPPED := fopen open stat opendir access remove unlink rename mkdir strcmp
ifneq ($(WII_SD_TEST),1)
WRAPPED += EXI_Select EXI_SelectSD
endif
comma := ,
LDFLAGS := $(MACHDEP) -Wl,--gc-sections $(addprefix -Wl$(comma)--wrap=,$(WRAPPED))
LIBPATHS := -L$(LIBOGC_LIB) $(addsuffix /lib,$(addprefix -L,$(PORTLIBS)))
LIBS := -lmpg123 -lz -lfat -logc -lm
# Python 3 with Pillow converts the game data. devkitPro's MSYS2 window does
# not see programs installed in Windows, so also look where the python.org
# installer puts Python, and take the first one that has Pillow.
PYTHON_CANDIDATES := $(shell command -v python3 python 2>/dev/null) \
	$(wildcard /c/Users/*/AppData/Local/Programs/Python/Python3*/python.exe) \
	$(wildcard /c/Python3*/python.exe)
PYTHON ?= $(firstword $(foreach p,$(PYTHON_CANDIDATES),$(if $(shell "$(p)" -c "import PIL" 2>/dev/null && echo ok),$(p))) \
	$(PYTHON_CANDIDATES) python)
CHECK_PYTHON = @"$(PYTHON)" -c "import PIL" 2>/dev/null || { \
	echo "Python 3 with Pillow was not found (tried: $(PYTHON))."; \
	echo "Install Python from python.org, then run: python -m pip install Pillow  (see README.md)"; \
	exit 1; }
DISC_NAME ?= GeometryDashGC

.PHONY: all assets disc clean
all: $(OUTPUT)/$(TARGET).dol assets

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(OUTPUT)/$(TARGET).elf: $(OBJECTS)
	@mkdir -p $(dir $@)
	$(CC) $^ $(LDFLAGS) $(LIBPATHS) $(LIBS) -o $@

assets:
	$(CHECK_PYTHON)
	"$(PYTHON)" tools/build_assets.py $(OUTPUT)/gdgc \
		$(if $(EXTERNAL_LEVELS),--external-levels "$(EXTERNAL_LEVELS)") $(if $(SAVED_SONGS),--saved-songs "$(SAVED_SONGS)")

-include $(OBJECTS:.o=.d)

$(BUILD)/apploader.elf: src/apploader/loader.c src/apploader/loader.ld
	@mkdir -p $(dir $@)
	$(CC) -mcpu=750 -msdata=none -Os -ffreestanding -fno-unwind-tables -fno-asynchronous-unwind-tables -nostdlib \
		-Wl,-T,src/apploader/loader.ld -Wl,--build-id=none $< -o $@

$(BUILD)/apploader.bin: $(BUILD)/apploader.elf
	$(OBJCOPY) -O binary $< $@

disc: $(OUTPUT)/GeometryDashGC.dol $(BUILD)/apploader.bin assets
	"$(PYTHON)" tools/build_disc.py $(OUTPUT)/$(DISC_NAME).iso $(OUTPUT)/GeometryDashGC.dol \
		$(BUILD)/apploader.bin $(OUTPUT)/gdgc

clean:
	rm -rf build $(OUTPUT)
