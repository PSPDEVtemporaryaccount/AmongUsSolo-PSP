#ifndef AMONGUS_OTA_BOOT_H
#define AMONGUS_OTA_BOOT_H
/* Shared on-card boot journal contract. The stable root launcher owns slot
   selection; the game calls ota_boot_mark_healthy only after initialization. */
int ota_boot_mark_healthy(void);
#endif
