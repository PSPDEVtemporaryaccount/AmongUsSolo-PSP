TARGET = AmongUsLauncher
OBJS = launcher.o systemctrl_user_imports.o
CFLAGS = -O2 -G0 -Wall
LIBS = -lpspdebug -lpspkernel -lpspctrl

BUILD_PRX = 1
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Among Us PSP

PSPSDK := $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
