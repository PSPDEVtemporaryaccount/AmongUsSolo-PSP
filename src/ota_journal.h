#ifndef AMONGUS_OTA_JOURNAL_H
#define AMONGUS_OTA_JOURNAL_H

#include <stdint.h>

#define OTA_JOURNAL_MAGIC 0x41554F54u
#define OTA_JOURNAL_FORMAT 1u
#define OTA_SLOT_A 0u
#define OTA_SLOT_B 1u
#define OTA_SLOT_NONE 0xFFFFFFFFu

typedef enum {
    OTA_STATE_STABLE = 0u,
    OTA_STATE_TRIAL = 1u
} OtaBootState;

/* Fixed-width fields keep the on-disk representation stable across builds. */
typedef struct {
    uint32_t magic;
    uint32_t format;
    uint32_t generation;
    uint32_t active_slot;   /* Last known-good slot until trial confirmation. */
    uint32_t previous_slot;
    uint32_t trial_slot;
    uint32_t state;
    uint32_t reserved[2];
    uint32_t checksum;
} OtaJournal;

void ota_journal_init(OtaJournal *journal);
void ota_journal_seal(OtaJournal *journal);
int ota_journal_valid(const OtaJournal *journal);
int ota_journal_select(const OtaJournal *copy_a,
                       const OtaJournal *copy_b,
                       OtaJournal *selected);
int ota_journal_begin_trial(const OtaJournal *current,
                            uint32_t target_slot,
                            OtaJournal *next);
int ota_journal_confirm_trial(const OtaJournal *current,
                              OtaJournal *next);
int ota_journal_rollback_trial(const OtaJournal *current,
                               OtaJournal *next);

#endif
