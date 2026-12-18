/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "journals.h"
#include "fuse_journals.h"
#include <stdio.h>

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
extern const fuse_journals_config_t journals_config;

/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Append three kinds of records and read one event by index.
 * @param  None.
 * @return Zero on success or one on failure.
 ******************************************************************************/
int main(void)
{
  if(fuse_journals_init(&journals_config) != FUSE_OK) return 1;
  if(fuse_journals_open(JOURNAL_SYSTEM) != FUSE_OK) return 1;
  if(fuse_journals_open(JOURNAL_BLACKBOX) != FUSE_OK) return 1;
  if(fuse_journals_open(JOURNAL_DEBUG) != FUSE_OK) return 1;

  // Save an event and keep its index.
  const system_log_t event = { .timestamp = 1750000000U, .event = 15U, .argument = 100U };
  uint64_t index = 0U;
  if(fuse_journals_append(JOURNAL_SYSTEM, &event, sizeof event, &index) != FUSE_OK) return 1;

  // Record a measurement in a separate partition.
  const blackbox_log_t sample = { .timestamp = 1750000000U, .voltage_mv = 12400U, .temperature = 25 };
  if(fuse_journals_append(JOURNAL_BLACKBOX, &sample, sizeof sample, NULL) != FUSE_OK) return 1;

  // Store a variable-length message including its terminator.
  const char message[] = "Device started";
  if(fuse_journals_append(JOURNAL_DEBUG, message, sizeof message, NULL) != FUSE_OK) return 1;

  // Read the event by its original index.
  system_log_t saved = { .timestamp = 0U, .event = 0U, .argument = 0U };
  if(fuse_journals_read(JOURNAL_SYSTEM, index, &saved, sizeof saved, NULL) != FUSE_OK) return 1;
  printf("Event %u, argument %u\n", (unsigned)saved.event, (unsigned)saved.argument);

  if(fuse_journals_close(JOURNAL_DEBUG) != FUSE_OK) return 1;
  if(fuse_journals_close(JOURNAL_BLACKBOX) != FUSE_OK) return 1;
  return fuse_journals_close(JOURNAL_SYSTEM) == FUSE_OK ? 0 : 1;
}
