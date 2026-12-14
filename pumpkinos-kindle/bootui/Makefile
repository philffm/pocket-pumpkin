# bootui for the Kindle (koxtoolchain), and a desktop simulator build
T ?= /opt/x-tools/arm-kindlehf-linux-gnueabihf/bin/arm-kindlehf-linux-gnueabihf
FBINK ?= /home/claude/FBInk

bootui: bootui.c font8x16.h
	$(T)-gcc -O2 -Wall -I$(FBINK) -o $@ $< -L$(FBINK)/Release -lfbink -lm && $(T)-strip $@
# the same program under the name usb.sh runs for "mount the drive?" (bootui -m)
usbask: bootui
	cp bootui usbask
sim: bootui.c font8x16.h
	gcc -O2 -Wall -DSIM -o bootui-sim bootui.c
font8x16.h: gen_font.py
	python3 gen_font.py
