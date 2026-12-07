# TungSign for Palm OS 5. Needs prc-tools (m68k-palmos-gcc), pilrc and the Palm OS SDK 5r4.
# Linux / WSL:  make            (SDK path: make SDK=/path/to/sdk-5r4/include)
SDK    ?= /opt/palmdev/palm-os-sdk/sdk-5r4/include
INCS   = -I$(SDK) -I$(SDK)/Core -I$(SDK)/Core/System -I$(SDK)/Core/UI -I$(SDK)/Core/Hardware \
         -I$(SDK)/Dynamic -I$(SDK)/Libraries -I$(SDK)/Libraries/PalmOSGlue -I$(SDK)/Extensions \
         -I$(SDK)/Extensions/ExpansionMgr -I$(SDK)/Extensions/Bluetooth
CC     = m68k-palmos-gcc
CFLAGS = -O2 -Wall $(INCS)

tungsign.prc: tungsign res.stamp
	build-prc -n TungSign -c PCsg -o $@ tungsign res/*.bin

tungsign: main.c render.c sign.c assets.h hot_assets.h
	$(CC) $(CFLAGS) -o $@ main.c

res.stamp: tungsign.rcp slider_armlet.dat sign_icon.bmp
	rm -rf res && mkdir res
	pilrc -q -I . tungsign.rcp res
	touch $@

clean:
	rm -rf tungsign tungsign.prc res res.stamp
