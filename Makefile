.SUFFIXES:
.DEFAULT_GOAL := all
ifeq ($(strip $(DEVKITARM)),)
$(error Install devkitPro NDS tools and run make in its MSYS terminal)
endif
ifeq ($(strip $(NITRO_FILES)),)
NITRO_FILES := $(CURDIR)/nitro
endif
export NITRO_FILES
include $(DEVKITARM)/ds_rules
TARGET := wordds
BUILD := build
SOURCES := source
INCLUDES := include
ARCH := -march=armv5te -mtune=arm946e-s
CFLAGS := -O2 -g -Wall -Wextra -std=gnu11 -ffunction-sections -fdata-sections $(ARCH) $(INCLUDE) -DARM9 -DNDS
ASFLAGS := -g $(ARCH)
LDFLAGS = -specs=ds_arm9.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)
LIBS := -lfilesystem -lfat -lnds9
LIBDIRS := $(LIBNDS) $(PORTLIBS)
GAME_TITLE := WordDS 2.3.1 CET-4 CET-6
GAME_SUBTITLE1 := Vocabulary Practice
GAME_SUBTITLE2 := R4 / Nintendo DS
export GAME_TITLE GAME_SUBTITLE1 GAME_SUBTITLE2

ifneq ($(BUILD),$(notdir $(CURDIR)))
export OUTPUT := $(CURDIR)/$(TARGET)
export VPATH := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR := $(CURDIR)/$(BUILD)
CFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
export OFILES := $(CFILES:.c=.o)
export INCLUDE := $(foreach dir,$(INCLUDES),-iquote $(CURDIR)/$(dir)) $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)
export LD := $(CC)
.PHONY: all $(BUILD) clean
all: $(BUILD)
	@$(DEVKITARM)/bin/arm-none-eabi-size $(TARGET).elf | awk 'NR == 2 { print "ARM9 image + static RAM:", $$4, "bytes"; if ($$4 > 3500000) { print "RAM budget exceeded"; exit 1 } }'
$(BUILD):
	@test -f source/font_data.c || (echo 'Missing font: restore source/font_data.c from the update package'; exit 1)
	@grep -q WORDDS_FULL_BUILD source/demo_data.c || (echo 'Run python tools/fetch_cet6.py and python tools/prepare.py to import BOTH full decks'; exit 1)
	@grep -q WORDDS_MEDIA_READY source/demo_data.c || (echo 'Missing UK media: replace .github/workflows/build.yml with workflow/build.yml, then start a NEW workflow run'; exit 1)
	@test -s $(NITRO_FILES)/voice-uk.pak || (echo 'Missing embedded speech: run python3 tools/stage_nitro.py'; exit 1)
	@mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
clean:
	@rm -f build/*.o build/*.d wordds.elf wordds.nds wordds.map
else
DEPENDS := $(OFILES:.o=.d)
all: $(OUTPUT).nds
$(OUTPUT).nds: $(OUTPUT).elf $(NITRO_FILES)/voice-uk.pak
$(OUTPUT).elf: $(OFILES)
-include $(DEPENDS)
endif
