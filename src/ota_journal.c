#include "ota_journal.h"
#include <stddef.h>
#include <string.h>

static uint32_t crc32_bytes(const unsigned char *data, size_t length)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    for (i = 0; i < length; ++i) {
        unsigned int bit;
        crc ^= data[i];
        for (bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
    }
    return ~crc;
}

void ota_journal_seal(OtaJournal *journal)
{
    if (!journal) return;
    journal->magic = OTA_JOURNAL_MAGIC;
    journal->format = OTA_JOURNAL_FORMAT;
    journal->checksum = crc32_bytes((const unsigned char *)journal,
                                    offsetof(OtaJournal, checksum));
}

void ota_journal_init(OtaJournal *journal)
{
    if (!journal) return;
    memset(journal, 0, sizeof(*journal));
    journal->generation = 1u;
    journal->active_slot = OTA_SLOT_A;
    journal->previous_slot = OTA_SLOT_NONE;
    journal->trial_slot = OTA_SLOT_NONE;
    journal->state = OTA_STATE_STABLE;
    ota_journal_seal(journal);
}

int ota_journal_valid(const OtaJournal *journal)
{
    uint32_t expected;
    if (!journal || journal->magic != OTA_JOURNAL_MAGIC ||
        journal->format != OTA_JOURNAL_FORMAT)
        return 0;
    if (journal->active_slot > OTA_SLOT_B ||
        (journal->state != OTA_STATE_STABLE &&
         journal->state != OTA_STATE_TRIAL))
        return 0;
    if (journal->state == OTA_STATE_STABLE &&
        journal->trial_slot != OTA_SLOT_NONE)
        return 0;
    if (journal->state == OTA_STATE_TRIAL &&
        (journal->trial_slot > OTA_SLOT_B ||
         journal->trial_slot == journal->active_slot))
        return 0;
    expected = crc32_bytes((const unsigned char *)journal,
                           offsetof(OtaJournal, checksum));
    return expected == journal->checksum;
}

/* Signed subtraction handles generation wraparound as long as copies differ
   by fewer than 2^31 writes, which is far beyond realistic PSP use. */
static int generation_is_newer(uint32_t a, uint32_t b)
{
    return (int32_t)(a - b) > 0;
}

int ota_journal_select(const OtaJournal *copy_a,
                       const OtaJournal *copy_b,
                       OtaJournal *selected)
{
    int valid_a, valid_b;
    if (!selected) return 0;
    valid_a = ota_journal_valid(copy_a);
    valid_b = ota_journal_valid(copy_b);
    if (!valid_a && !valid_b) return 0;
    if (valid_a && (!valid_b ||
        generation_is_newer(copy_a->generation, copy_b->generation)))
        *selected = *copy_a;
    else
        *selected = *copy_b;
    return 1;
}

int ota_journal_begin_trial(const OtaJournal *current,
                            uint32_t target_slot,
                            OtaJournal *next)
{
    if (!ota_journal_valid(current) || !next ||
        target_slot > OTA_SLOT_B || current->state != OTA_STATE_STABLE ||
        target_slot == current->active_slot)
        return 0;
    *next = *current;
    next->generation++;
    next->previous_slot = current->active_slot;
    next->trial_slot = target_slot;
    next->state = OTA_STATE_TRIAL;
    ota_journal_seal(next);
    return 1;
}

int ota_journal_confirm_trial(const OtaJournal *current, OtaJournal *next)
{
    if (!ota_journal_valid(current) || !next ||
        current->state != OTA_STATE_TRIAL)
        return 0;
    *next = *current;
    next->generation++;
    next->active_slot = current->trial_slot;
    next->trial_slot = OTA_SLOT_NONE;
    next->state = OTA_STATE_STABLE;
    ota_journal_seal(next);
    return 1;
}

int ota_journal_rollback_trial(const OtaJournal *current, OtaJournal *next)
{
    if (!ota_journal_valid(current) || !next ||
        current->state != OTA_STATE_TRIAL)
        return 0;
    *next = *current;
    next->generation++;
    next->trial_slot = OTA_SLOT_NONE;
    next->state = OTA_STATE_STABLE;
    ota_journal_seal(next);
    return 1;
}
