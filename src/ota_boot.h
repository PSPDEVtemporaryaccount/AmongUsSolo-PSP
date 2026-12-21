#ifndef AMONGUS_OTA_BOOT_H
#define AMONGUS_OTA_BOOT_H
/* Shared checksummed A/B boot journal used by launcher, game and updater. */
int ota_boot_mark_healthy(void);
int ota_boot_active_slot(void);
int ota_boot_begin_trial(int target_slot);
#endif
