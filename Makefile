ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>/devkitARM")
endif

TARGET      := FileExplorer3DS
BUILD       := build
SOURCES     := source
INCLUDES    := include

LIBCTRU_DIR := $(shell dirname $$(dirname $$(find /opt/devkitpro -name "3ds.h" | head -n 1)))
PORTLIBS    := /opt/devkitpro/portlibs/3ds

ARCH        := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS      := -g -Wall -O2 -mword-relocations -fomit-frame-pointer -ffunction-sections $(ARCH) -I$(LIBCTRU_DIR)/include -I$(PORTLIBS)/include -D__3DS__
CXXFLAGS    := $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++11
ASFLAGS     := -g $(ARCH)
LDFLAGS     := -specs=3dsx.specs -g $(ARCH) -L$(LIBCTRU_DIR)/lib -L$(PORTLIBS)/lib -Wl,-Map,$(notdir $*.map)
LD          := arm-none-eabi-gcc

LIBS        := -lquirc -lcitro2d -lcitro3d -lctru -lm

export OUTPUT   := $(CURDIR)/$(TARGET)
export VPATH    := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR  := $(CURDIR)/$(BUILD)

CFILES      := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
export OFILES   := $(CFILES:.c=.o)

include $(DEVKITARM)/3ds_rules

.PHONY: all cia clean

all: $(OUTPUT).3dsx

cia: $(OUTPUT).elf
	@mkdir -p $(BUILD)
	@bannertool makesmdh -s "FileExplorer3DS" -l "SD Card Explorer & QR Scanner" -p "DawGamingYT" -i $(BUILD)/icon.png -si $(BUILD)/icon_small.png -o $(BUILD)/icon.smdh
	@bannertool makebanner -i $(BUILD)/banner.png -a $(BUILD)/audio.wav -o $(BUILD)/banner.bnr
	@makerom -f cia -o $(OUTPUT).cia -elf $(OUTPUT).elf -rsf app.rsf -icon $(BUILD)/icon.smdh -banner $(BUILD)/banner.bnr

$(OUTPUT).3dsx: $(OUTPUT).elf
$(OUTPUT).elf: $(OFILES)

clean:
	@rm -fr $(BUILD) $(OUTPUT).3dsx $(OUTPUT).elf $(OUTPUT).cia

-include $(DEPSDIR)/*.d
