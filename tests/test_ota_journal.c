#include "../src/ota_journal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    OtaJournal a, b, selected, trial, committed, rolled_back;

    ota_journal_init(&a);
    assert(ota_journal_valid(&a));
    assert(a.active_slot == OTA_SLOT_A);
    assert(a.state == OTA_STATE_STABLE);

    /* A second valid copy with a newer generation wins. */
    b = a;
    b.generation++;
    ota_journal_seal(&b);
    assert(ota_journal_select(&a, &b, &selected));
    assert(selected.generation == b.generation);

    /* A torn/corrupt copy is ignored in favour of the intact copy. */
    b.checksum ^= 0x100u;
    assert(ota_journal_select(&a, &b, &selected));
    assert(selected.generation == a.generation);
    assert(!ota_journal_select(&b, &b, &selected));

    /* Trial boot never replaces the last known-good slot prematurely. */
    assert(ota_journal_begin_trial(&a, OTA_SLOT_B, &trial));
    assert(ota_journal_valid(&trial));
    assert(trial.state == OTA_STATE_TRIAL);
    assert(trial.active_slot == OTA_SLOT_A);
    assert(trial.previous_slot == OTA_SLOT_A);
    assert(trial.trial_slot == OTA_SLOT_B);

    assert(!ota_journal_begin_trial(&trial, OTA_SLOT_A, &selected));
    assert(ota_journal_confirm_trial(&trial, &committed));
    assert(ota_journal_valid(&committed));
    assert(committed.state == OTA_STATE_STABLE);
    assert(committed.active_slot == OTA_SLOT_B);
    assert(committed.trial_slot == OTA_SLOT_NONE);

    assert(ota_journal_rollback_trial(&trial, &rolled_back));
    assert(ota_journal_valid(&rolled_back));
    assert(rolled_back.state == OTA_STATE_STABLE);
    assert(rolled_back.active_slot == OTA_SLOT_A);
    assert(rolled_back.trial_slot == OTA_SLOT_NONE);

    puts("OTA journal tests: OK");
    return 0;
}
