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
#include "fuse_raw.h"
#include "fal.h"
#ifndef RAW_ONLY
#include "custom.h"
#include "fuse_kv.h"
#include "fuse_journals.h"
#endif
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
static uint8_t memory_s[10U * TEST_SECTOR];
static bool locked_f = false;
static bool busy_f = false;
static bool fail_f = false;

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Reject contention and recursive entry.
 * @param  None.
 * @return True on acquisition.
 ******************************************************************************/
static bool test_lock(void)
{
  assert(!locked_f);
  if(busy_f) return false;
  locked_f = true;
  return true;
}

/*******************************************************************************
 * @brief  Release the shared storage lock.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void test_unlock(void)
{
  assert(locked_f);
  locked_f = false;
}

/*******************************************************************************
 * @brief  Read from the test device while locked.
 * @param  offset Device offset.
 * @param  out Destination.
 * @param  size Number of bytes.
 * @return Transferred byte count.
 ******************************************************************************/
static int test_read(long offset, uint8_t* out, size_t size)
{
  assert(locked_f && offset >= 0 && (size_t)offset + size <= sizeof memory_s);
  if(fail_f) return (int)size - 1;
  memcpy(out, memory_s + offset, size);
  return (int)size;
}

/*******************************************************************************
 * @brief  Program the simulated NOR without erasing.
 * @param  offset Device offset.
 * @param  data Source bytes.
 * @param  size Number of bytes.
 * @return Transferred byte count.
 ******************************************************************************/
static int test_write(long offset, const uint8_t* data, size_t size)
{
  assert(locked_f && offset >= 0 && (size_t)offset + size <= sizeof memory_s);
  assert(offset % 4 == 0 && size % 4U == 0U);
  if(fail_f) return (int)size - 1;
  for(size_t i = 0; i < size; ++i) memory_s[offset + i] &= data[i];
  return (int)size;
}

/*******************************************************************************
 * @brief  Erase aligned test sectors.
 * @param  offset Device offset.
 * @param  size Number of bytes.
 * @return Transferred byte count or negative error.
 ******************************************************************************/
static int test_erase(long offset, size_t size)
{
  assert(locked_f && offset >= 0 && (size_t)offset + size <= sizeof memory_s);
  assert(offset % TEST_SECTOR == 0 && size % TEST_SECTOR == 0U);
  if(fail_f) return -1;
  memset(memory_s + offset, 0xFF, size);
  return (int)size;
}

const struct fal_flash_dev test_nor =
{
  .name = "nor",
  .addr = 0U,
  .len = sizeof memory_s,
  .blk_size = TEST_SECTOR,
  .ops = { .init = NULL, .read = test_read, .write = test_write, .erase = test_erase },
  .write_gran = 32U
};

/*******************************************************************************
 * @brief  Check byte bounds, erase alignment, write granularity and short transfers.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void test_raw(void)
{
  const uint32_t word = 1234U;
  uint32_t out = 0U;
  const size_t offset = TEST_SECTOR - sizeof word;
  busy_f = true;
  assert(fuse_raw_read(PART_RAW, 0U, &out, sizeof out) == FUSE_BUSY);
  busy_f = false;
  assert(fuse_raw_read(FUSE_PART_COUNT, 0U, &out, sizeof out) == FUSE_ARGUMENT);
  assert(fuse_raw_write(PART_RAW, 0U, NULL, 1U) == FUSE_ARGUMENT);
  assert(fuse_raw_erase(PART_RAW, 0U, 0U) == FUSE_ARGUMENT);
  assert(fuse_raw_read(PART_RAW, SIZE_MAX, &out, sizeof out) == FUSE_RANGE);
  assert(fuse_raw_write(PART_RAW, 4U, &word, SIZE_MAX) == FUSE_RANGE);
  assert(fuse_raw_write(PART_RAW, 1U, &word, sizeof word) == FUSE_RANGE);
  assert(fuse_raw_write(PART_RAW, 0U, &word, 3U) == FUSE_RANGE);
  assert(fuse_raw_erase(PART_RAW, 0U, TEST_SECTOR - 1U) == FUSE_RANGE);
  assert(fuse_raw_erase(PART_RAW, 0U, TEST_SECTOR * 2U) == FUSE_RANGE);
  assert(fuse_raw_erase(PART_RAW, 0U, TEST_SECTOR) == FUSE_OK);
  assert(fuse_raw_write(PART_RAW, offset, &word, sizeof word) == FUSE_OK);
  assert(!memcmp(memory_s + TEST_SECTOR + offset, &word, sizeof word));
  assert(fuse_raw_read(PART_RAW, offset, &out, sizeof out) == FUSE_OK && out == word);
  fail_f = true;
  assert(fuse_raw_read(PART_RAW, offset, &out, sizeof out) == FUSE_IO);
  assert(fuse_raw_write(PART_RAW, offset, &word, sizeof word) == FUSE_IO);
  assert(fuse_raw_erase(PART_RAW, 0U, TEST_SECTOR) == FUSE_IO);
  fail_f = false;
  assert(!locked_f);
}

#ifndef RAW_ONLY
/*******************************************************************************
 * @brief  Check key metadata, user operations and partition isolation.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void test_custom(void)
{
  static const fuse_journal_t table[] =
  {
    { .id = 1U, .partition = PART_HISTORY, .size = sizeof(uint32_t), .flags = FUSE_JOURNALS_NONE }
  };
  static const fuse_journals_config_t config = { .table = table, .count = 1U, .lock = NULL, .unlock = NULL };
  const fuse_partition_t id = FUSE_PART_CUSTOM;
  bool exists = true;
  size_t size = 0U;
  uint32_t boots = 0U;
  assert(FUSE_KV_PART_COUNT == 1 && FUSE_TS_PART_COUNT == 1);
  assert(fuse_journals_init(&config) == FUSE_OK);
  assert(fuse_journals_open(1U) == FUSE_OK);
  assert(fuse_kv_open(PART_RAW) == FUSE_ACCESS);
  assert(fuse_kv_open(PART_HISTORY) == FUSE_ACCESS);
  assert(fuse_kv_size(id, "boots", &size) == FUSE_NOT_READY);
  assert(fuse_kv_open(id) == FUSE_OK);
  assert(fuse_kv_exists(id, "boots", &exists) == FUSE_OK && !exists);
  assert(fuse_kv_size(id, "boots", &size) == FUSE_ABSENT);
  assert(custom_count_boot(&boots) == FUSE_OK && boots == 1U);
  assert(fuse_journals_append(1U, &boots, sizeof boots, NULL) == FUSE_OK);
  assert(fuse_raw_erase(id, 0U, TEST_SECTOR) == FUSE_ACCESS);
  assert(fuse_raw_write(PART_HISTORY, 0U, &boots, sizeof boots) == FUSE_ACCESS);
  assert(fuse_raw_read(id, 0U, &boots, sizeof boots) == FUSE_ACCESS);
  test_raw();
  assert(fuse_kv_close(id) == FUSE_OK);
  assert(fuse_kv_open_safe(id) == FUSE_OK);
  assert(fuse_kv_exists(id, "boots", &exists) == FUSE_OK && exists);
  assert(fuse_kv_size(id, "boots", &size) == FUSE_OK && size == sizeof boots);
  assert(fuse_kv_remove(id, "boots") == FUSE_ACCESS);
  assert(fuse_kv_clear(id) == FUSE_ACCESS);
  assert(fuse_kv_close(id) == FUSE_OK);
  assert(fuse_kv_open(id) == FUSE_OK);
  assert(custom_count_boot(&boots) == FUSE_OK && boots == 2U);
  assert(fuse_kv_remove(id, "boots") == FUSE_OK);
  assert(fuse_kv_remove(id, "boots") == FUSE_ABSENT);
  assert(fuse_kv_write(id, "a", "abc", 4U) == FUSE_OK);
  assert(fuse_kv_write(id, "b", "xyz", 4U) == FUSE_OK);
  assert(fuse_kv_clear(id) == FUSE_OK);
  assert(fuse_kv_exists(id, "a", &exists) == FUSE_OK && !exists);
  assert(fuse_kv_size(id, "b", &size) == FUSE_ABSENT);
  assert(custom_count_boot(&boots) == FUSE_OK && boots == 1U);
  assert(fuse_journals_read(1U, 1U, &boots, sizeof boots, NULL) == FUSE_OK && boots == 1U);
  fail_f = true;
  assert(fuse_kv_clear(id) == FUSE_IO);
  fail_f = false;
  assert(fuse_kv_clear(id) == FUSE_NOT_READY);
  assert(fuse_kv_open(id) == FUSE_OK);
  assert(custom_count_boot(&boots) == FUSE_OK && boots == 2U);
  assert(fuse_kv_close(id) == FUSE_OK);
  assert(fuse_journals_close(1U) == FUSE_OK);
}
#endif

/*******************************************************************************
 * @brief  Run the RAW-only or mixed storage profile.
 * @param  None.
 * @return Zero after all checks pass.
 ******************************************************************************/
int main(void)
{
  memset(memory_s, 0xFF, sizeof memory_s);
  assert(fuse_core_set_lock(test_lock, test_unlock) == FUSE_OK);
#ifdef RAW_ONLY
  test_raw();
  puts("PASS RAW without FlashDB");
#else
  test_custom();
  puts("PASS Custom, mixed KV/TS/RAW");
#endif
  return 0;
}
