#ifndef AMONGUS_OTA_UPDATE_H
#define AMONGUS_OTA_UPDATE_H

#define OTA_STATUS_IDLE 0
#define OTA_STATUS_CONNECTING 1
#define OTA_STATUS_CHECKING 2
#define OTA_STATUS_UP_TO_DATE 3
#define OTA_STATUS_AVAILABLE 4
#define OTA_STATUS_DOWNLOADING 5
#define OTA_STATUS_VERIFYING 6
#define OTA_STATUS_READY_REBOOT 7
#define OTA_STATUS_ERROR 8

int ota_update_status(void);
const char *ota_update_message(void);
const char *ota_update_version(void);
int ota_update_progress(void);
int ota_update_start_check(int profile);
int ota_update_start_install(void);
int ota_update_reboot_to_launcher(void);

#endif
