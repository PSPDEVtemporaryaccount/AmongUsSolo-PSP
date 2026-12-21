
TARGET = AmongUsSolo
OBJS = main.o src/ai.o src/voice_engine.o src/ota_boot.o src/ota_update.o

INCDIR = ./src
VERSION ?= 0.5.6
CFLAGS = -O2 -G0 -Wall -DAMONGUS_VERSION=\"$(VERSION)\"
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti
ASFLAGS = $(CFLAGS)

LIBS = -Lbuild/ota-transport/psp-transport/prefix/lib -Lbuild/ota-transport -lpspgu -lpspdebug -lpspdisplay -lpspctrl -lpspaudio -lpspkernel -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -ltilefinch_psp_entropy_mbedtls -ltilefinch_psp_entropy -leverest -lp256m -lpspnet -lpspnet_inet -lpspnet_apctl -lpspwlan -lpsputility -lpng -lz -lm

BUILD_PRX = 1
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Among Us Solo PSP

PSPSDK := $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
