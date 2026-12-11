# SPDX-License-Identifier: GPL-3.0-or-later
CORE := emulator.c battle.c buzzer.c core/cpu.c core/hw.c core/tamalib.c
FLAGS := -std=gnu11 -O2 -DV1_TS_EXACT -DV1_LINK -DV1_REGB
DEVKITARM ?= $(DEVKITPRO)/devkitARM
CTRU := $(DEVKITPRO)/libctru
PYTHON ?= python3
ARMCC := $(DEVKITARM)/bin/arm-none-eabi-gcc
ARMFLAGS := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
OUT := 3ds/DigitalMonster/DigitalMonster

.PHONY: all host clean
all: $(OUT).3dsx
host: probe

probe: host.c $(CORE) emulator.h buzzer.h battle.h $(wildcard core/*.h)
	$(CC) $(FLAGS) host.c $(CORE) -o $@

top_art.h: pack_art.py $(wildcard assets/*.png custom/Normal_Gameplay_Customisation/backgrounds/*.png)
	$(PYTHON) pack_art.py $@

# The artwork folders include spaces. Track PNG revisions through the archive layout.
custom_pngs := $(shell find custom -name '*.png' | sed 's/ /\\ /g')
bottom_art.h: pack_bottom.py $(custom_pngs) $(wildcard bottom/*/*.png roster/*.png roster/*/*.png wireless_art/*.png online_art/*.png notice_art/*/*.png file_page/*/*.png) challenge.h
	$(PYTHON) pack_bottom.py > $@

button_pcm.h: pack_bottom.py bottom/MiddleLayer/Button.wav
	$(PYTHON) pack_bottom.py sound > $@

$(OUT).elf: top_art.h bottom_art.h button_pcm.h main.c challenge.c challenge.h wireless.c wireless.h audio_3ds.c audio_3ds.h ui.c ui.h slots.c slots.h roms.c roms.h roster.c roster.h music.c music.h appearance.h $(CORE) emulator.h buzzer.h battle.h $(wildcard core/*.h)
	mkdir -p $(dir $@)
	$(ARMCC) $(FLAGS) $(ARMFLAGS) -D__3DS__ -I$(CTRU)/include -specs=3dsx.specs main.c challenge.c wireless.c audio_3ds.c ui.c slots.c roms.c roster.c music.c $(CORE) -L$(CTRU)/lib -lctru -lm -o $@

launcher_icon.png: assets/icon.png
	$(PYTHON) -c 'from PIL import Image; Image.open("$<").convert("RGB").resize((48, 48), Image.Resampling.LANCZOS).save("$@")'

$(OUT).smdh: launcher_icon.png Makefile
	mkdir -p $(dir $@)
	$(DEVKITPRO)/tools/bin/smdhtool --create "Digital Monster Ver. 3DS" "Digital Monster Ver. 3DS" "Digimon 3DS Project" $< $@

%.3dsx: %.elf %.smdh
	$(DEVKITPRO)/tools/bin/3dsxtool $< $@ --smdh=$(word 2,$^)

clean:
	rm -f probe top_art.h bottom_art.h button_pcm.h launcher_icon.png $(OUT).smdh $(OUT).elf $(OUT).3dsx
