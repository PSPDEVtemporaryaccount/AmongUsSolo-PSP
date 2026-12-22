#ifndef AMONGUS_PSP_SYSTEMCTRL_STUBS_H
#define AMONGUS_PSP_SYSTEMCTRL_STUBS_H

#include <psploadexec_kernel.h>

/* Optional CFW import: a null weak symbol keeps PPSSPP/stock PSP usable. */
int sctrlKernelLoadExecVSHMs2(const char *path,
                              struct SceKernelLoadExecVSHParam *param)
    __attribute__((weak));

#endif
