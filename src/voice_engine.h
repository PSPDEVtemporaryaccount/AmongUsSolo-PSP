#ifndef PSP_VOICE_ENGINE_H
#define PSP_VOICE_ENGINE_H

/* PSP Voice Engine - capture foundation for the future speech recognizer.
 * This module captures mono PCM from the PSP microphone and measures signal
 * level. It does NOT yet convert arbitrary speech into text.
 */
int psp_voice_init(void);
int psp_voice_capture_level(int *level);
void psp_voice_shutdown(void);

#endif
