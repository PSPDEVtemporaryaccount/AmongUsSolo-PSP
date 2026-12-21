
TARGET = AmongUsSolo
OBJS = main.o src/ai.o src/voice_engine.o src/ota_boot.o src/ota_update.o

INCDIR = ./src
CFLAGS = -O2 -G0 -Wall
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti
ASFLAGS = $(CFLAGS)

LIBS = -lpspgu -lpspdebug -lpspdisplay -lpspctrl -lpspaudio -lpspkernel -lpng -lz -lm -lpspnet -lpspnet_inet -lpspnet_apctl -lpsphttp -lpspssl -lpspwlan -lpsputility

BUILD_PRX = 1
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Among Us Solo PSP

PSPSDK := $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
