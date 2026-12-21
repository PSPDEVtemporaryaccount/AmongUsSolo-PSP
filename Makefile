
TARGET = AmongUsPSP
OBJS = main.o src/ai.o src/voice_engine.o src/ota_boot.o src/ota_update.o

INCDIR = ./src
VERSION ?= 0.5.6
CFLAGS = -O2 -G0 -Wall -flto -DAMONGUS_VERSION=\"$(VERSION)\" -Ithird_party/tilefinch_transport/internal/include -Ibuild/ota-transport/psp-transport/prefix/include
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti
ASFLAGS = $(CFLAGS)

LIBS = -Lbuild/ota-transport/psp-transport/prefix/lib -Lbuild/ota-transport -Wl,--start-group -lpspgu -lpspdebug -lpspdisplay -lpspctrl -lpspaudio -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -ltilefinch_psp_entropy_mbedtls -ltilefinch_psp_entropy -leverest -lp256m -lpspnet -lpspnet_inet -lpspnet_apctl -lpspwlan -lpsputility -lpspuser -lpspkernel -lpng -lz -lm -Wl,--end-group

BUILD_PRX = 1
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Among Us PSP

PSPSDK := $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
