
TARGET = AmongUsPSP
OBJS = main.o src/adhoc_multiplayer.o src/ai.o src/voice_engine.o src/ota_boot.o src/ota_update.o systemctrl_user_imports.o

INCDIR = ./src
VERSION ?= 0.5.6
OTA_TEST_BUILD ?= 0
CFLAGS = -O2 -G0 -Wall -flto -DAMONGUS_VERSION=\"$(VERSION)\" -Ithird_party/tilefinch_transport/internal/include -Ibuild/ota-transport/psp-transport/prefix/include -DOTA_TEST_BUILD=$(OTA_TEST_BUILD)
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti
ASFLAGS = $(CFLAGS)

LIBS = -Wl,--allow-multiple-definition -Lbuild/ota-transport/psp-transport/prefix/lib -Lbuild/ota-transport -Wl,--start-group -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -ltilefinch_psp_entropy_mbedtls -ltilefinch_psp_entropy -leverest -lp256m -Wl,--end-group -lpspgu -lpspdebug -lpspdisplay -lpspctrl -lpspaudio -lpspnet -lpspnet_inet -lpspnet_apctl -lpspnet_adhoc -lpspnet_adhocctl -lpspwlan -lpsputility -lpspuser -lpspkernel -lpng -lz -lm

BUILD_PRX = 1
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Among Us PSP

PSPSDK := $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
