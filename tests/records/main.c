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
#include "fuse_kv.h"
#include "fal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#if FUSE_USE_COLLECTIONS
#include "fuse_collections.h"
#endif
#if FUSE_USE_SENSORS
#include "fuse_sensors.h"
#endif

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
#ifdef NDEBUG
#error "Tests require assertions"
#endif

/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
static uint8_t memory_s[TEST_AREA_SIZE * FUSE_PART_COUNT];
static size_t reads_s;
static size_t writes_s;
static bool flash_locked_f;
static bool module_locked_f;
static bool flash_busy_f;
static bool module_busy_f;
static bool fail_read_f;
static bool fail_write_f;

#if FUSE_USE_COLLECTIONS
FUSE_TABLE(static const fuse_collection_t, entries,
  { 21U, "card",  512U,             10U },
  {  5U, "value", sizeof(uint32_t),  3U }
);
#endif

#if FUSE_USE_SENSORS
static uint32_t sensors_s[2];
static uint16_t signals_s[2];
FUSE_TABLE(static const fuse_sensor_slot_t, slots,
  { 10U, "slot_a", sizeof sensors_s[0], &sensors_s[0], sizeof signals_s[0], &signals_s[0] },
  { 42U, "slot_b", sizeof sensors_s[1], &sensors_s[1], sizeof signals_s[1], &signals_s[1] }
);
#endif

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Acquire the test flash lock.
 * @param  None.
 * @return False if busy.
 ******************************************************************************/
static bool flash_lock(void)
{
  assert(!flash_locked_f);
  if(flash_busy_f) return false;
  flash_locked_f = true;
  return true;
}

/*******************************************************************************
 * @brief  Release the test flash lock.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void flash_unlock(void)
{
  assert(flash_locked_f);
  flash_locked_f = false;
}

/*******************************************************************************
 * @brief  Acquire the test module lock.
 * @param  None.
 * @return False if busy.
 ******************************************************************************/
static bool module_lock(void)
{
  assert(!flash_locked_f);
  assert(!module_locked_f);
  if(module_busy_f) return false;
  module_locked_f = true;
  return true;
}

/*******************************************************************************
 * @brief  Release the test module lock.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void module_unlock(void)
{
  assert(!flash_locked_f);
  assert(module_locked_f);
  module_locked_f = false;
}

/*******************************************************************************
 * @brief  Read the test NOR.
 * @param  offset Device offset.
 * @param  out Destination.
 * @param  size Byte count.
 * @return Bytes read or negative error.
 ******************************************************************************/
static int test_read(long offset, uint8_t* out, size_t size)
{
  assert(flash_locked_f && offset >= 0 && (size_t)offset + size <= sizeof memory_s);
  ++reads_s;
  if(fail_read_f) return -1;
  memcpy(out, memory_s + offset, size);
  return (int)size;
}

/*******************************************************************************
 * @brief  Program the test NOR.
 * @param  offset Device offset.
 * @param  data Source.
 * @param  size Byte count.
 * @return Bytes written or negative error.
 ******************************************************************************/
static int test_write(long offset, const uint8_t* data, size_t size)
{
  assert(flash_locked_f && offset >= 0 && (size_t)offset + size <= sizeof memory_s);
  ++writes_s;
  if(fail_write_f) return -1;
  for(size_t i = 0; i < size; ++i) memory_s[offset + i] &= data[i];
  return (int)size;
}

/*******************************************************************************
 * @brief  Erase test NOR sectors.
 * @param  offset Device offset.
 * @param  size Byte count.
 * @return Bytes erased.
 ******************************************************************************/
static int test_erase(long offset, size_t size)
{
  assert(flash_locked_f && offset >= 0 && (size_t)offset + size <= sizeof memory_s);
  assert(offset % 4096 == 0 && size % 4096U == 0U);
  ++writes_s;
  memset(memory_s + offset, 0xFF, size);
  return (int)size;
}

const struct fal_flash_dev test_nor =
{
  .name = "nor",
  .addr = 0U,
  .len = sizeof memory_s,
  .blk_size = 4096U,
  .ops = { .init = NULL, .read = test_read, .write = test_write, .erase = test_erase },
  .write_gran = 1U
};

#if FUSE_USE_COLLECTIONS
static const fuse_collections_config_t collections_config =
{
  .partition = FUSE_PART_COLLECTIONS,
  .table = entries,
  .count = entries_count,
  .flags = FUSE_COLLECTIONS_NONE,
  .lock = module_lock,
  .unlock = module_unlock
};

/*******************************************************************************
 * @brief  Exercise sparse records, capacity, repeated updates and replacement.
 * @param  restart True in the new process loading the saved image.
 * @return None.
 ******************************************************************************/
static void test_collections(bool restart)
{
  uint16_t count = 0U;
  uint16_t index = 77U;
  uint32_t value = 0U;
  uint8_t card[512] = {0};
  assert(fuse_collections_open() == FUSE_NOT_READY);
  fuse_collections_config_t bad = collections_config;
  fuse_collection_t invalid[] = { entries[0], entries[1] };
  bad.table = invalid;
  invalid[1].key = entries[0].key;
  assert(fuse_collections_init(&bad) == FUSE_CONFIG);
  invalid[1] = entries[1];
  invalid[1].size = FUSE_KV_MAX_VALUE + 1U;
  assert(fuse_collections_init(&bad) == FUSE_CONFIG);
  invalid[1] = entries[1];
  invalid[1].capacity = UINT16_MAX;
  assert(fuse_collections_init(&bad) == FUSE_OK);
  assert(fuse_collections_open() == FUSE_CONFIG && !writes_s);
  bad = collections_config;
  bad.partition = FUSE_PART_EXTRA;
  bad.flags = FUSE_COLLECTIONS_CHECK_ON_OPEN;
  assert(fuse_kv_open(FUSE_PART_EXTRA) == FUSE_OK);
  assert(fuse_kv_write(FUSE_PART_EXTRA, "value.00001", &value, 1U) == FUSE_OK);
  assert(fuse_kv_close(FUSE_PART_EXTRA) == FUSE_OK);
  assert(fuse_collections_init(&bad) == FUSE_OK);
  fuse_storage_report_t report;
  assert(fuse_collections_open_report(&report) == FUSE_INVALID && report.skipped == 1U);
  bad.flags |= FUSE_COLLECTIONS_REMOVE_INVALID;
  assert(fuse_collections_init(&bad) == FUSE_OK);
  assert(fuse_collections_open_report(&report) == FUSE_OK && report.removed == 1U);
  assert(fuse_collections_close() == FUSE_OK);
  assert(fuse_collections_init(&collections_config) == FUSE_OK);
  assert(fuse_collections_count() == 2U && fuse_collections_at(0U) == fuse_collections_find(21U));
  assert(fuse_collections_init(NULL) == FUSE_ARGUMENT);
  assert(fuse_kv_open(FUSE_PART_COLLECTIONS) == FUSE_ACCESS);
  assert(fuse_collections_open() == FUSE_OK);
  assert(fuse_collections_open() == FUSE_BUSY);
  assert(fuse_collections_init(&collections_config) == FUSE_BUSY);
  if(restart)
  {
    assert(fuse_collections_get_count(5U, &count) == FUSE_OK && count == 2U);
    assert(fuse_collections_get(5U, 0U, &value, sizeof value) == FUSE_OK && value == 999U);
    assert(fuse_collections_get(5U, 1U, &value, sizeof value) == FUSE_ABSENT);
    assert(fuse_collections_get(21U, 9U, card, sizeof card) == FUSE_OK && card[511] == 10U);
    return;
  }
  assert(fuse_collections_get_count(5U, &count) == FUSE_OK && !count);
  assert(fuse_collections_set(5U, 2U, &value, sizeof value) == FUSE_OK);
  assert(fuse_collections_get_count(5U, &count) == FUSE_OK && count == 1U);
  assert(fuse_collections_get(5U, 2U, &value, 1U) == FUSE_SIZE);
  assert(fuse_collections_remove(5U, 2U) == FUSE_OK);
  assert(fuse_collections_get(5U, 3U, &value, sizeof value) == FUSE_RANGE);
  assert(fuse_collections_remove(6U, 0U) == FUSE_UNKNOWN_ID);
  assert(fuse_collections_add(5U, &value, 1U, &index) == FUSE_SIZE && index == 77U);
  assert(fuse_collections_remove(5U, 0U) == FUSE_ABSENT);
  module_busy_f = true;
  assert(fuse_collections_get_count(5U, &count) == FUSE_BUSY);
  module_busy_f = false;
  flash_busy_f = true;
  assert(fuse_collections_add(5U, &value, sizeof value, &index) == FUSE_BUSY && !module_locked_f);
  flash_busy_f = false;

  for(uint16_t i = 0U; i < 10U; ++i)
  {
    card[511] = (uint8_t)(i + 1U);
    assert(fuse_collections_add(21U, card, sizeof card, &index) == FUSE_OK && index == i);
  }
  assert(fuse_collections_add(21U, card, sizeof card, &index) == FUSE_FULL);
  for(value = 0U; value < 3U; ++value)
  {
    assert(fuse_collections_add(5U, &value, sizeof value, &index) == FUSE_OK && index == value);
  }
  assert(fuse_collections_remove(5U, 1U) == FUSE_OK);
  assert(fuse_collections_get_count(5U, &count) == FUSE_OK && count == 2U);
  assert(fuse_collections_add(5U, &value, sizeof value, &index) == FUSE_OK && index == 1U);
  assert(fuse_collections_remove(5U, 1U) == FUSE_OK);
  for(value = 0U; value < 1000U; ++value)
  {
    assert(fuse_collections_set(5U, 0U, &value, sizeof value) == FUSE_OK);
  }
  assert(fuse_collections_close() == FUSE_OK);
  assert(fuse_collections_get_count(5U, &count) == FUSE_NOT_READY);
  assert(fuse_collections_open() == FUSE_OK);
  assert(fuse_collections_get(5U, 2U, &value, sizeof value) == FUSE_OK && value == 2U);
  assert(fuse_collections_get(21U, 9U, card, sizeof card) == FUSE_OK && card[511] == 10U);
  fail_read_f = true;
  assert(fuse_collections_add(5U, &value, sizeof value, &index) == FUSE_IO);
  fail_read_f = false;
  assert(fuse_collections_close() == FUSE_OK);
  assert(fuse_collections_open() == FUSE_OK);
}
#endif

#if FUSE_USE_SENSORS
static const fuse_sensors_config_t sensors_config =
{
  .partition = FUSE_PART_SENSORS,
  .table = slots,
  .count = slots_count,
  .flags = FUSE_SENSORS_NONE,
  .validate = NULL,
  .lock = module_lock,
  .unlock = module_unlock
};

/*******************************************************************************
 * @brief  Check restoration, independent signal lifetimes and failure handling.
 * @param  restart True after restoring the Flash image in a fresh process.
 * @return None.
 ******************************************************************************/
static void test_sensors(bool restart)
{
  uint16_t sample = 0U;
  uint32_t sensor = 100U;
  uint32_t revision = 99U;
  assert(fuse_sensors_open() == FUSE_NOT_READY);
  fuse_sensors_config_t bad = sensors_config;
  fuse_sensor_slot_t invalid[] = { slots[0], slots[1] };
  bad.table = invalid;
  invalid[1].signal = invalid[0].signal;
  assert(fuse_sensors_init(&bad) == FUSE_CONFIG);
  invalid[1] = invalid[0];
  assert(fuse_sensors_init(&bad) == FUSE_CONFIG);
  bad = sensors_config;
  bad.partition = FUSE_PART_EXTRA;
  assert(fuse_kv_open(FUSE_PART_EXTRA) == FUSE_OK);
  assert(fuse_sensors_init(&bad) == FUSE_BUSY);
  // A valid first slot followed by an incompatible record must not expose a partial table.
  assert(fuse_kv_write(FUSE_PART_EXTRA, "slot_a", &sensor, sizeof sensor) == FUSE_OK);
  assert(fuse_kv_write(FUSE_PART_EXTRA, "slot_b", &sample, sizeof sample) == FUSE_OK);
  assert(fuse_kv_close(FUSE_PART_EXTRA) == FUSE_OK);
  assert(fuse_sensors_init(&bad) == FUSE_OK);
  assert(fuse_sensors_open() == FUSE_INVALID);
  assert(fuse_sensors_get(10U, &sensor, sizeof sensor) == FUSE_NOT_READY);
  assert(!sensors_s[0] && !sensors_s[1]);
  fuse_storage_report_t report;
  bad.flags = FUSE_SENSORS_SKIP_INVALID;
  assert(fuse_sensors_init(&bad) == FUSE_OK);
  assert(fuse_sensors_open_report(&report) == FUSE_OK && report.skipped == 1U);
  assert(fuse_sensors_get(10U, &sensor, sizeof sensor) == FUSE_OK && sensor == 100U);
  assert(fuse_sensors_get(42U, &sensor, sizeof sensor) == FUSE_ABSENT);
  assert(fuse_sensors_close() == FUSE_OK);
  bad.flags = FUSE_SENSORS_REMOVE_INVALID;
  assert(fuse_sensors_init(&bad) == FUSE_OK);
  assert(fuse_sensors_open_report(&report) == FUSE_OK && report.removed == 1U);
  assert(fuse_sensors_close() == FUSE_OK);
  assert(fuse_sensors_init(&sensors_config) == FUSE_OK);
  assert(fuse_kv_open(FUSE_PART_EXTRA) == FUSE_OK);
  assert(fuse_kv_close(FUSE_PART_EXTRA) == FUSE_OK);
#if FUSE_USE_COLLECTIONS
  bad.partition = FUSE_PART_COLLECTIONS;
  assert(fuse_sensors_init(&bad) == FUSE_BUSY);
#endif
  assert(fuse_kv_open(FUSE_PART_SENSORS) == FUSE_ACCESS);
  assert(fuse_sensors_find(42U) == fuse_sensors_at(1U) && fuse_sensors_count() == 2U);
  assert(!fuse_sensors_at(2U) && !fuse_sensors_find(11U));
#if FUSE_USE_COLLECTIONS
  assert(fuse_collections_close() == FUSE_OK);
  assert(fuse_sensors_init(&bad) == FUSE_BUSY);
  assert(fuse_kv_open(FUSE_PART_COLLECTIONS) == FUSE_ACCESS);
  assert(fuse_collections_open() == FUSE_OK);
#endif
  assert(fuse_sensors_open() == FUSE_OK && fuse_sensors_open() == FUSE_BUSY);
  assert(fuse_sensors_write(10U, &sample, sizeof sample) == FUSE_ABSENT);
  assert(fuse_sensors_read(10U, &sample, sizeof sample, &revision) == FUSE_ABSENT);
  assert(revision == 99U);
  if(restart)
  {
    assert(fuse_sensors_get(42U, &sensor, sizeof sensor) == FUSE_OK && sensor == 200U);
    assert(fuse_sensors_read(42U, &sample, sizeof sample, &revision) == FUSE_OK && !sample && !revision);
    assert(fuse_sensors_get(10U, &sensor, sizeof sensor) == FUSE_ABSENT);
    return;
  }
  assert(fuse_sensors_set(11U, &sensor, sizeof sensor) == FUSE_UNKNOWN_ID);
  assert(fuse_sensors_set(42U, &sensor, 1U) == FUSE_SIZE);
  assert(fuse_sensors_set(42U, &sensor, sizeof sensor) == FUSE_OK);
  assert(fuse_sensors_read(42U, &sample, sizeof sample, &revision) == FUSE_OK && !revision && !sample);
  const size_t reads = reads_s;
  const size_t writes = writes_s;
  flash_busy_f = true;
  assert(fuse_sensors_write(42U, &sample, sizeof sample) == FUSE_OK);
  assert(fuse_sensors_read(42U, &sample, sizeof sample, &revision) == FUSE_OK && revision == 1U);
  sample = 17U;
  assert(fuse_sensors_write(42U, &sample, 1U) == FUSE_SIZE);
  assert(fuse_sensors_read(42U, &sample, 1U, &revision) == FUSE_SIZE);
  assert(fuse_sensors_write(42U, NULL, sizeof sample) == FUSE_ARGUMENT);
  assert(fuse_sensors_read(42U, NULL, sizeof sample, NULL) == FUSE_ARGUMENT);
  assert(fuse_sensors_write(42U, &sample, sizeof sample) == FUSE_OK);
  assert(fuse_sensors_write(42U, &sample, sizeof sample) == FUSE_OK);
  assert(fuse_sensors_read(42U, &sample, sizeof sample, &revision) == FUSE_OK && revision == 2U);
  assert(fuse_sensors_get(42U, &sensor, sizeof sensor) == FUSE_OK && sensor == 100U);
  assert(fuse_sensors_rem(42U) == FUSE_BUSY && !module_locked_f);
  flash_busy_f = false;
  module_busy_f = true;
  assert(fuse_sensors_write(42U, &sample, sizeof sample) == FUSE_BUSY);
  module_busy_f = false;
  assert(fuse_sensors_set(42U, &sensor, sizeof sensor) == FUSE_OK);
  assert(fuse_sensors_read(42U, &sample, sizeof sample, NULL) == FUSE_OK && sample == 17U);
  assert(reads_s == reads && writes_s == writes);

  assert(fuse_sensors_set(10U, &sensor, sizeof sensor) == FUSE_OK);
  assert(fuse_sensors_write(10U, &sample, sizeof sample) == FUSE_OK);
  sensor = 200U;
  assert(fuse_sensors_set(42U, &sensor, sizeof sensor) == FUSE_OK);
  assert(fuse_sensors_read(42U, &sample, sizeof sample, &revision) == FUSE_OK && !sample && !revision);
  assert(fuse_sensors_read(10U, &sample, sizeof sample, &revision) == FUSE_OK && sample == 17U);
  assert(fuse_sensors_rem(10U) == FUSE_OK && fuse_sensors_rem(10U) == FUSE_ABSENT);
  assert(fuse_sensors_write(10U, &sample, sizeof sample) == FUSE_ABSENT);
  assert(fuse_sensors_close() == FUSE_OK);
  fail_read_f = true;
  assert(fuse_sensors_open() == FUSE_IO);
  assert(fuse_sensors_get(42U, &sensor, sizeof sensor) == FUSE_NOT_READY);
  fail_read_f = false;
  assert(fuse_sensors_open() == FUSE_OK);
  fail_write_f = true;
  assert(fuse_sensors_set(10U, &sensor, sizeof sensor) == FUSE_IO);
  fail_write_f = false;
  assert(fuse_sensors_get(10U, &sensor, sizeof sensor) == FUSE_NOT_READY);
  assert(fuse_sensors_open() == FUSE_OK);
  assert(fuse_sensors_get(10U, &sensor, sizeof sensor) == FUSE_ABSENT);
  assert(fuse_sensors_write(42U, &sample, sizeof sample) == FUSE_OK);
}
#endif

/*******************************************************************************
 * @brief  Run standalone or save and reload only Flash across two processes.
 * @param  argc Argument count.
 * @param  argv Optional image path and restart flag.
 * @return Zero after all assertions succeed.
 ******************************************************************************/
int main(int argc, char** argv)
{
  const bool restart = argc == 3;
  memset(memory_s, 0xFF, sizeof memory_s);
  if(restart)
  {
    FILE* image = fopen(argv[1], "rb");
    assert(image && fread(memory_s, 1U, sizeof memory_s, image) == sizeof memory_s);
    assert(!fclose(image));
  }
  assert(fuse_core_set_lock(flash_lock, flash_unlock) == FUSE_OK);
#if FUSE_USE_COLLECTIONS
  test_collections(restart);
#endif
#if FUSE_USE_SENSORS
  test_sensors(restart);
#endif
  if(argc == 2)
  {
    FILE* image = fopen(argv[1], "wb");
    assert(image && fwrite(memory_s, 1U, sizeof memory_s, image) == sizeof memory_s);
    assert(!fclose(image));
  }
#if FUSE_USE_COLLECTIONS
  assert(fuse_collections_close() == FUSE_OK);
#endif
#if FUSE_USE_SENSORS
  assert(fuse_sensors_close() == FUSE_OK);
#endif
  assert(!module_locked_f && !flash_locked_f);
  printf("PASS collections=%d sensors=%d restart=%d\n", FUSE_USE_COLLECTIONS, FUSE_USE_SENSORS, restart);
  return 0;
}

