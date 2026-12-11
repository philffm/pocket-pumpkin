# vault and vaultui for the Kindle (koxtoolchain), and a desktop simulator build of vaultui
T ?= /opt/x-tools/arm-kindlehf-linux-gnueabihf/bin/arm-kindlehf-linux-gnueabihf
FBINK ?= /home/claude/FBInk

all: vault vaultui
vault: vault.c
	$(T)-gcc -O2 -Wall -o $@ $< && $(T)-strip $@
vaultui: vaultui.c font.h
	$(T)-gcc -O2 -Wall -I$(FBINK) -o $@ $< -L$(FBINK)/Release -lfbink -lm && $(T)-strip $@
sim: vault.c vaultui.c font.h
	gcc -O2 -o vault-host vault.c && gcc -O2 -DSIM -o vaultui-sim vaultui.c -lm && ./vault-host test
font.h: gen_font.py
	python3 gen_font.py
