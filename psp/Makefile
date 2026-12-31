# Super Skidders for the PSP.   make: the program   make data: everything in data/, from the PC game's files (see README)
TARGET = SuperSkidders
OBJS = src/main.o
CFLAGS = -O3 -G0 -std=gnu17 -Wall -Wno-unused-function -Wno-unused-variable -Wno-misleading-indentation -fsingle-precision-constant -fno-math-errno -fno-trapping-math -fno-strict-aliasing
LIBS = -lpspgu -lpspaudio -lpsppower -lpspmath -lpspfpu -lpsprtc -lm
BUILD_PRX = 1
PSP_FW_VERSION = 600
# 64 MB on the models that have it; the game also fits in the 32 MB of the first PSP
PSP_LARGE_MEMORY = 1
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Super Skidders
PSP_EBOOT_ICON = $(or $(wildcard ICON0.PNG),NULL)
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
src/main.o: $(wildcard src/*.c src/*.h) src/gen_sim.c
# the PC game's driving, with one number that only fits in a double made bigger steps
src/gen_sim.c: ../src/sim.c
	sed 's/1e12 + i;/1e12 + i * 1e9;/' $< > $@
# a zip to unpack on the memory stick
zip: EBOOT.PBP
	rm -rf pack SuperSkidders-PSP.zip && mkdir -p pack/PSP/GAME/SuperSkidders && cp -r EBOOT.PBP data ../licenses pack/PSP/GAME/SuperSkidders/ && cd pack && python3 -m zipfile -c ../SuperSkidders-PSP.zip PSP && cd .. && rm -rf pack
