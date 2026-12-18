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
#include "flash.h"
#include "fuse_signals.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
static bool locked_f = false;
static bool busy_f = false;
static size_t locks = 0U;
static volatile uint16_t voltage = 42U;
static uint8_t enabled = 0U;
static uint8_t command = 0U;
static char label[4] = {0};

FUSE_TABLE(static const fuse_signal_t, signals,
  // ID   Name       Type              Access   Size            Value     Initial
  { 0U,   "voltage", FUSE_TYPE_U16,    FUSE_RO, sizeof voltage, &voltage, NULL },
  { 7U,   "enabled", FUSE_TYPE_BOOL,   FUSE_RW, sizeof enabled, &enabled, &(const uint8_t){1U} },
  { 10U,  "command", FUSE_TYPE_U8,     FUSE_WO, sizeof command, &command, NULL },
  { 700U, "label",   FUSE_TYPE_STRING, FUSE_RW, sizeof label,   &label,   (const char[4]){"abc"} }
);

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Detect nested calls and simulate contention.
 * @param  None.
 * @return True when the test lock is acquired.
 ******************************************************************************/
static bool test_lock(void)
{
  assert(!locked_f);
  if(busy_f) return false;
  ++locks;
  locked_f = true;
  return true;
}

/*******************************************************************************
 * @brief  Verify a matching acquisition.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void test_unlock(void)
{
  assert(locked_f);
  locked_f = false;
}

/*******************************************************************************
 * @brief  Exercise RAM access with the storage modules linked but not initialized.
 * @param  None.
 * @return Zero if all assertions pass.
 ******************************************************************************/
int main(void)
{
  const fuse_signals_config_t config =
  {
    .table = signals,
    .count = signals_count,
    .flags = FUSE_SIGNALS_CHECK_MAGIC,
    .lock = test_lock,
    .unlock = test_unlock
  };
  uint16_t value = 3300U;
  uint16_t out = 99U;
  assert(fuse_signals_restore_defaults() == FUSE_NOT_READY);
  assert(fuse_signals_count() == 0U && !fuse_signals_find(0U));
  assert(fuse_signals_get(0U, &out, sizeof out) == FUSE_NOT_READY);
  assert(fuse_signals_set(7U, &enabled, sizeof enabled) == FUSE_NOT_READY);

  fuse_signals_config_t bad = config;
  bad.flags = UINT32_C(0x80000000);
  assert(fuse_signals_init(&bad) == FUSE_CONFIG);
  bad = config;
  bad.unlock = NULL;
  assert(fuse_signals_init(&bad) == FUSE_CONFIG);
  fuse_signal_t duplicate[] = { signals[0], signals[0] };
  bad = config;
  bad.table = duplicate;
  bad.count = 2U;
  assert(fuse_signals_init(&bad) == FUSE_CONFIG);
  duplicate[1] = signals[1];
  duplicate[1].initial = &(const uint8_t){2U};
  assert(fuse_signals_init(&bad) == FUSE_CONFIG);
  assert(voltage == 42U && !locks);

  busy_f = true;
  assert(fuse_signals_init(&config) == FUSE_BUSY);
  assert(voltage == 42U && !fuse_signals_count());
  busy_f = false;
  assert(fuse_signals_init(&config) == FUSE_OK);
  assert(voltage == 0U && enabled == 1U && !strcmp(label, "abc"));
  assert(fuse_signals_count() == 4U && !fuse_signals_at(4U));
  assert(fuse_signals_find(700U) == fuse_signals_at(3U));
  assert(fuse_signals_get(2U, &out, sizeof out) == FUSE_UNKNOWN_ID);
  assert(fuse_signals_get(10U, &out, sizeof out) == FUSE_ACCESS);
  assert(fuse_signals_get(0U, &out, 1U) == FUSE_SIZE);
  assert(fuse_signals_set(0U, &value, sizeof value) == FUSE_ACCESS);
  assert(fuse_signals_publish(0U, &value, 1U) == FUSE_SIZE);
  assert(fuse_signals_set(7U, &(uint8_t){2U}, 1U) == FUSE_RANGE);
  assert(fuse_signals_publish(700U, "abcd", 4U) == FUSE_RANGE);
  assert(voltage == 0U && enabled == 1U && !strcmp(label, "abc"));

  busy_f = true;
  assert(fuse_signals_publish(0U, &value, sizeof value) == FUSE_BUSY);
  assert(fuse_signals_get(0U, &out, sizeof out) == FUSE_BUSY);
  assert(out == 99U && voltage == 0U && locks == 1U);
  busy_f = false;
  assert(fuse_signals_publish(0U, &value, sizeof value) == FUSE_OK);
  assert(fuse_signals_get(0U, &out, sizeof out) == FUSE_OK && out == value);
  assert(fuse_signals_set(10U, &(uint8_t){5U}, 1U) == FUSE_OK && command == 5U);
  assert(!locked_f && locks == 4U);

  // A matching marker preserves all fields. A failed reset must preserve the marker too.
  busy_f = true;
  assert(fuse_signals_restore_defaults() == FUSE_BUSY);
  assert(fuse_signals_init(&config) == FUSE_BUSY);
  busy_f = false;
  assert(fuse_signals_init(&config) == FUSE_OK && voltage == value && command == 5U);

  assert(fuse_signals_set(7U, &(uint8_t){0U}, 1U) == FUSE_OK);
  assert(fuse_signals_set(700U, "xyz", 4U) == FUSE_OK);
  assert(fuse_signals_restore_defaults() == FUSE_OK);
  assert(voltage == 0U && command == 0U && enabled == 1U && !strcmp(label, "abc"));
  assert(fuse_signals_publish(0U, &value, sizeof value) == FUSE_OK);
  assert(fuse_signals_init(&config) == FUSE_OK && voltage == value);

  fuse_signals_config_t plain = config;
  plain.flags = FUSE_SIGNALS_NONE;
  assert(fuse_signals_init(&plain) == FUSE_OK && voltage == 0U);
  assert(fuse_signals_publish(0U, &value, sizeof value) == FUSE_OK);
  assert(fuse_signals_init(&plain) == FUSE_OK && voltage == 0U);
  assert(fuse_signals_publish(0U, &value, sizeof value) == FUSE_OK);
  assert(fuse_signals_init(&config) == FUSE_OK && voltage == 0U);
  assert(fuse_signals_publish(0U, &value, sizeof value) == FUSE_OK);
  assert(fuse_signals_init(&config) == FUSE_OK && voltage == value);
  assert(!locked_f && !test_flash_get()->reads && !test_flash_get()->writes && !test_flash_get()->erases);
  puts("PASS signals: access, publish, sizes, defaults, retained RAM, lock, no flash I/O");
  return 0;
}
