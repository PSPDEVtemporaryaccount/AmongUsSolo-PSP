#include <pspkernel.h>
#include <pspctrl.h>
#include <psploadexec.h>
#include <pspiofilemgr.h>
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
    const char *target = (!have || (old.generation & 1u)) ? STATE0 : STATE1;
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
    return sceKernelLoadExec(path, &param);
}

int main(void)
{
    SceCtrlData pad;
    OtaState state;
    unsigned slot;
    int have_state;

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    sceCtrlReadBufferPositive(&pad, 1);
    have_state = load_state(&state);

    if (state.trial_pending) {
        if (state.trial_started) {
            /* The trial did not confirm healthy startup: roll back. */
            state.active_slot = state.previous_slot;
            state.trial_pending = 0;
            state.trial_started = 0;
            store_state(&state);
        } else {
            /* Mark the trial before handoff. A crash before health confirmation
               is detected on the next launch and restores the previous slot. */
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
    if ((pad.Buttons & PSP_CTRL_LTRIGGER) && state.previous_slot != slot)
        slot = state.previous_slot;

    if (!have_state) {
        state.active_slot = SLOT_A;
        state.previous_slot = SLOT_A;
        state.trial_pending = 0;
        state.trial_started = 0;
        store_state(&state);
    }

    sceKernelDelayThread(100000);
    if (launch_slot(slot) < 0) {
        /* If active slot cannot be loaded, make one attempt at the other slot. */
        unsigned fallback = slot == SLOT_A ? SLOT_B : SLOT_A;
        launch_slot(fallback);
    }
    /* sceKernelLoadExec() returns only when the handoff failed.
       Keep the launcher alive instead of terminating PPSSPP/the game session. */
    for (;;) {
        sceKernelDelayThread(1000000);
    }
}
