#include <pspkernel.h>
#include <pspctrl.h>
#include <psploadexec.h>
#include <psploadexec_kernel.h>
#include "psp_systemctrl_stubs.h"
#include <pspiofilemgr.h>
#include <pspdebug.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

PSP_MODULE_INFO("Among Us PSP", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define ROOT "ms0:/PSP/GAME/AmongUsSolo-PSP"
#define DATA ROOT "/data"
#define STATE0 DATA "/ota-state.0"
#define STATE1 DATA "/ota-state.1"
#define STATE_TMP DATA "/ota-state.tmp"
#define MAGIC 0x41555342u
#define SLOT_A 0
#define SLOT_B 1

typedef struct {
    uint32_t magic;
    uint32_t generation;
    uint32_t active_slot;
    uint32_t previous_slot;
    uint32_t trial_pending;
    uint32_t trial_started;
    uint32_t crc32;
} OtaState;

static uint32_t crc32_bytes(const void *data, unsigned length)
{
    const unsigned char *p = (const unsigned char *)data;
    uint32_t crc = 0xFFFFFFFFu;
    unsigned i;
    while (length--) {
        crc ^= *p++;
        for (i = 0; i < 8; ++i)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
    }
    return ~crc;
}

static int read_state_file(const char *path, OtaState *state)
{
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    int n;
    uint32_t expected;
    if (fd < 0) return 0;
    n = sceIoRead(fd, state, sizeof(*state));
    sceIoClose(fd);
    if (n != (int)sizeof(*state) || state->magic != MAGIC) return 0;
    expected = state->crc32;
    state->crc32 = 0;
    if (crc32_bytes(state, sizeof(*state)) != expected) return 0;
    state->crc32 = expected;
    if (state->active_slot > SLOT_B || state->previous_slot > SLOT_B ||
        state->trial_pending > 1 || state->trial_started > 1) return 0;
    return 1;
}

static int load_state(OtaState *state)
{
    OtaState a, b;
    int va = read_state_file(STATE0, &a);
    int vb = read_state_file(STATE1, &b);
    if (!va && !vb) {
        memset(state, 0, sizeof(*state));
        state->magic = MAGIC;
        state->active_slot = SLOT_A;
        state->previous_slot = SLOT_A;
        return 0;
    }
    *state = (!vb || (va && a.generation >= b.generation)) ? a : b;
    return 1;
}

static int store_state(OtaState *state)
{
    OtaState old;
    int have = load_state(&old);
    const char *target = (!have || !(old.generation & 1u)) ? STATE0 : STATE1;
    SceUID fd;
    state->magic = MAGIC;
    state->generation = have ? old.generation + 1u : 1u;
    state->crc32 = 0;
    state->crc32 = crc32_bytes(state, sizeof(*state));
    sceIoMkdir(DATA, 0777);
    fd = sceIoOpen(STATE_TMP, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0) return 0;
    if (sceIoWrite(fd, state, sizeof(*state)) != (int)sizeof(*state)) {
        sceIoClose(fd);
        sceIoRemove(STATE_TMP);
        return 0;
    }
    sceIoClose(fd);
    sceIoRemove(target);
    if (sceIoRename(STATE_TMP, target) < 0) {
        sceIoRemove(STATE_TMP);
        return 0;
    }
    return 1;
}

static int launch_slot(unsigned slot)
{
    char path[160];
    SceKernelLoadExecParam param;
    int n = snprintf(path, sizeof(path),
        ROOT "/slot-%c/EBOOT.PBP", slot == SLOT_A ? 'a' : 'b');
    if (n <= 0 || n >= (int)sizeof(path)) return -1;
    memset(&param, 0, sizeof(param));
    param.size = sizeof(param);
    param.args = (SceSize)(strlen(path) + 1);
    param.argp = path;
    /*
     * Les firmwares CFW récents exposent un handoff VSH pour lancer un
     * autre EBOOT homebrew depuis la Memory Stick. Le LoadExec standard
     * reste le secours pour PPSSPP et les environnements sans SystemCtrl.
     */
    {
        struct SceKernelLoadExecVSHParam cfw_param;
        int cfw_result;
        memset(&cfw_param, 0, sizeof(cfw_param));
        cfw_param.size = sizeof(cfw_param);
        cfw_param.args = (SceSize)(strlen(path) + 1);
        cfw_param.argp = (void *)path;
        cfw_param.key = "game";
        cfw_param.unk5 = 0x10000;
        cfw_result = sctrlKernelLoadExecVSHMs2(path, &cfw_param);
        if (cfw_result >= 0) return cfw_result;
    }
    return sceKernelLoadExec(path, &param);
}

static void wait_for_retry(unsigned *slot)
{
    SceCtrlData pad;
    unsigned previous = *slot;
    for (;;) {
        sceCtrlReadBufferPositive(&pad, 1);
        if (pad.Buttons & PSP_CTRL_CROSS) { *slot = SLOT_A; return; }
        if (pad.Buttons & PSP_CTRL_CIRCLE) { *slot = SLOT_B; return; }
        if (pad.Buttons & PSP_CTRL_LTRIGGER) { *slot = previous == SLOT_A ? SLOT_B : SLOT_A; return; }
        if (pad.Buttons & PSP_CTRL_START) return;
        if (pad.Buttons & PSP_CTRL_SELECT) { *slot = 2; return; }
        sceKernelDelayThread(50000);
    }
}

int main(void)
{
    SceCtrlData pad;
    OtaState state;
    unsigned slot;
    int have_state;
    int result_a = 0;
    int result_b = 0;

    pspDebugScreenInit();
    pspDebugScreenSetBackColor(0x000000);
    pspDebugScreenSetTextColor(0xFFFFFF);
    pspDebugScreenClear();
    pspDebugScreenPrintf("AMONG US PSP\nDemarrage du launcher...\n");

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    sceCtrlReadBufferPositive(&pad, 1);
    have_state = load_state(&state);

    if (state.trial_pending) {
        if (state.trial_started) {
            state.active_slot = state.previous_slot;
            state.trial_pending = 0;
            state.trial_started = 0;
            store_state(&state);
        } else {
            state.trial_started = 1;
            if (!store_state(&state)) {
                state.active_slot = state.previous_slot;
                state.trial_pending = 0;
                state.trial_started = 0;
                store_state(&state);
            }
        }
    }

    slot = state.active_slot;
    if ((pad.Buttons & PSP_CTRL_LTRIGGER) && state.previous_slot != slot) {
        /* A deliberate L-trigger rollback is persistent, not a one-boot detour. */
        state.active_slot = state.previous_slot;
        state.trial_pending = 0;
        state.trial_started = 0;
        if (!store_state(&state)) {
            /* store_state returns zero on failure; still try the known-good slot. */
        }
        slot = state.active_slot;
    }

    if (!have_state) {
        state.active_slot = SLOT_A;
        state.previous_slot = SLOT_A;
        state.trial_pending = 0;
        state.trial_started = 0;
        store_state(&state);
    }

    sceKernelDelayThread(100000);
    if (slot == SLOT_A) {
        result_a = launch_slot(SLOT_A);
        if (result_a >= 0) result_a = -1;
        result_b = launch_slot(SLOT_B);
        if (result_b >= 0) result_b = -1;
    } else {
        result_b = launch_slot(SLOT_B);
        if (result_b >= 0) result_b = -1;
        result_a = launch_slot(SLOT_A);
        if (result_a >= 0) result_a = -1;
    }

    for (;;) {
        pspDebugScreenClear();
        pspDebugScreenSetXY(0, 0);
        pspDebugScreenPrintf("AMONG US PSP - ECHEC DE DEMARRAGE\n");
        pspDebugScreenPrintf("---------------------------------\n\n");
        pspDebugScreenPrintf("Slot A : %08X\n", (unsigned)result_a);
        pspDebugScreenPrintf("Slot B : %08X\n\n", (unsigned)result_b);
        pspDebugScreenPrintf("Chemins testes :\n");
        pspDebugScreenPrintf(ROOT "/slot-a/EBOOT.PBP\n");
        pspDebugScreenPrintf(ROOT "/slot-b/EBOOT.PBP\n\n");
        pspDebugScreenPrintf("Croix = relancer A | Rond = relancer B\n");
        pspDebugScreenPrintf("L = autre slot | Start = reessayer\n");
        pspDebugScreenPrintf("Select = relire l'etat OTA\n");

        wait_for_retry(&slot);
        if (slot == 2) {
            have_state = load_state(&state);
            slot = state.active_slot;
            continue;
        }
        if (slot == SLOT_A) {
            result_a = launch_slot(SLOT_A);
            if (result_a >= 0) result_a = -1;
        } else {
            result_b = launch_slot(SLOT_B);
            if (result_b >= 0) result_b = -1;
        }
    }
}
