#ifndef AMONGUS_PSP_SYSTEMCTRL_STUBS_H
#define AMONGUS_PSP_SYSTEMCTRL_STUBS_H

#include <stdint.h>
#include <psploadexec_kernel.h>

/* Optional weak imports supplied by compatible PSP custom firmware.
   On stock firmware and PPSSPP, the standard LoadExec fallback is used. */
int sctrlKernelLoadExecVSHMs2(const char *path,
                              struct SceKernelLoadExecVSHParam *param);

#endif
