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
#include "fuse_journals.h"
#include "fuse_kv.h"
#include "fal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
#define TEST_SECTOR_SIZE 512U

/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
enum { RING = 8, STOP = 42 };

/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
static uint8_t memory_s[FUSE_PART_COUNT * AREA];
static int fail_write_s;
static bool fail_read_f, fail_erase_f, busy_f, locked_f;

/*******************************************************************************
 * Local function prototypes
 ******************************************************************************/
static int test_read(long offset, uint8_t* out, size_t size);
static int test_write(long offset, const uint8_t* data, size_t size);
static int test_erase(long offset, size_t size);

/*******************************************************************************
 * Test device and journal table
 ******************************************************************************/
const struct fal_flash_dev test_nor =
{
  .name = "nor",
  .addr = 0U,
  .len = sizeof memory_s,
  .blk_size = TEST_SECTOR_SIZE,
  .ops = { .init = NULL, .read = test_read, .write = test_write, .erase = test_erase },
  .write_gran = 1U
};

static bool module_lock(void)
{
  assert(!locked_f);
  if(busy_f) return false;
  locked_f = true;
  return true;
}

static void module_unlock(void)
{
  assert(locked_f);
  locked_f = false;
}

FUSE_TABLE(static const fuse_journal_t, entries,
  { RING, PART_RING, sizeof(uint32_t), FUSE_JOURNALS_ROLLOVER | FUSE_JOURNALS_CHECK_ON_OPEN },
  { STOP, PART_STOP, 80U,              FUSE_JOURNALS_VARIABLE }
);

static const fuse_journals_config_t config =
{
  .table = entries,
  .count = entries_count,
  .lock = module_lock,
  .unlock = module_unlock
};

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Read a bounded range from the test NOR.
 * @param  offset Device offset.
 * @param  out Read buffer.
 * @param  size Requested bytes.
 * @return Byte count or negative error.
 ******************************************************************************/
static int test_read(long offset, uint8_t* out, size_t size)
{
  assert(offset >= 0 && (size_t)offset + size <= sizeof memory_s);
  if(fail_read_f) return -1;
  memcpy(out, memory_s + offset, size);
  return (int)size;
}

/*******************************************************************************
 * @brief  Program the test NOR with optional fault injection.
 * @param  offset Device offset.
 * @param  data Source bytes.
 * @param  size Requested bytes.
 * @return Byte count or negative error.
 ******************************************************************************/
static int test_write(long offset, const uint8_t* data, size_t size)
{
  assert(offset >= 0 && (size_t)offset + size <= sizeof memory_s);
  if(fail_write_s && --fail_write_s == 0) return -1;
  for(size_t i = 0; i < size; ++i) memory_s[offset + i] &= data[i];
  return (int)size;
}

/*******************************************************************************
 * @brief  Erase aligned test sectors.
 * @param  offset Device offset.
 * @param  size Requested bytes.
 * @return Byte count or negative error.
 ******************************************************************************/
static int test_erase(long offset, size_t size)
{
  assert(offset >= 0 && (size_t)offset + size <= sizeof memory_s);
  assert(offset % 512 == 0 && size % 512U == 0);
  if(fail_erase_f) return -1;
  memset(memory_s + offset, 0xFF, size);
  return (int)size;
}

/*******************************************************************************
 * @brief  Verify the retained interval and every surviving record.
 * @param  last Expected last index.
 * @return None.
 ******************************************************************************/
static void check_ring(uint32_t last)
{
  uint32_t out = 0U;
  fuse_journals_info_t info = { .first = 0U, .last = 0U, .count = 0U };
  assert(fuse_journals_get_info(RING, &info) == FUSE_OK);
  assert(info.first > 1U && info.last == last && info.count == last - info.first + 1U);
  assert(fuse_journals_read(RING, info.first - 1U, &out, sizeof out, NULL) == FUSE_ABSENT);
  for(uint64_t i = info.first; i <= last; ++i)
  {
    assert(fuse_journals_read(RING, i, &out, sizeof out, NULL) == FUSE_OK);
    assert(out == i);
  }
}

/*******************************************************************************
 * @brief  Check the first variable record and the full condition.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void check_stop(void)
{
  char out[80];
  size_t size = 0U;
  assert(fuse_journals_read(STOP, 1U, out, 2U, &size) == FUSE_SIZE && size == 6U);
  assert(fuse_journals_read(STOP, 1U, out, sizeof out, &size) == FUSE_OK);
  assert(size == 6U && !strcmp(out, "hello"));
  assert(fuse_journals_append(STOP, out, sizeof out, NULL) == FUSE_FULL);
}

/*******************************************************************************
 * @brief  Interrupt every successive program operation during rollover.
 * @param  value Next record and its expected index.
 * @param  before Partition image before changing sectors.
 * @return None.
 ******************************************************************************/
static void check_transition(uint32_t value, const uint8_t* before)
{
  uint64_t index = 0U;
  for(int cut = 1; cut <= 20; ++cut)
  {
    assert(fuse_journals_close(RING) == FUSE_OK);
    memcpy(memory_s + PART_RING * AREA, before, AREA);
    assert(fuse_journals_open(RING) == FUSE_OK);
    fail_write_s = cut;
    fuse_status_t status = fuse_journals_append(RING, &value, sizeof value, &index);
    fail_write_s = 0;
    if(status == FUSE_OK)
    {
      assert(index == value);
      return;
    }
    assert(status == FUSE_IO);
    assert(fuse_journals_open(RING) == FUSE_OK);
    check_ring(value - 1U);
    assert(fuse_journals_append(RING, &value, sizeof value, &index) == FUSE_OK && index == value);
    assert(fuse_journals_close(RING) == FUSE_OK);
    assert(fuse_journals_open(RING) == FUSE_OK);
    check_ring(value);
  }
  assert(0);
}

/*******************************************************************************
 * @brief  Check recovery, journal isolation and refusal to erase unknown data.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void check_faults(void)
{
  uint32_t value = 201U;
  uint64_t index = 0U;
  uint8_t before[AREA];
  assert(fuse_journals_close(RING) == FUSE_OK);
  memcpy(before, memory_s + PART_RING * AREA, AREA);
  fail_read_f = true;
  assert(fuse_journals_open(RING) == FUSE_IO);
  fail_read_f = false;
  assert(!memcmp(before, memory_s + PART_RING * AREA, AREA));
  assert(fuse_journals_open(RING) == FUSE_OK);
  assert(fuse_journals_append(RING, &value, sizeof value, &index) == FUSE_OK && index == value);

  // Fail after the slot is reserved. A retry must not consume an extra index.
  ++value;
  fail_write_s = 2;
  assert(fuse_journals_append(RING, &value, sizeof value, &index) == FUSE_IO);
  assert(fuse_journals_append(RING, &value, sizeof value, NULL) == FUSE_NOT_READY);
  assert(fuse_journals_open(RING) == FUSE_OK);
  assert(fuse_journals_append(RING, &value, sizeof value, &index) == FUSE_OK && index == value);
  check_ring(value);

  // Lose power after sealing a sector, just before erasing its successor.
  fail_erase_f = true;
  fuse_status_t status;
  do
  {
    memcpy(before, memory_s + PART_RING * AREA, AREA);
    ++value;
    status = fuse_journals_append(RING, &value, sizeof value, NULL);
    assert(value < 240U);
  } while(status == FUSE_OK);
  assert(status == FUSE_IO);
  fail_erase_f = false;
  assert(fuse_journals_open(RING) == FUSE_OK);
  check_ring(value - 1U);
  assert(fuse_journals_append(RING, &value, sizeof value, &index) == FUSE_OK && index == value);
  check_ring(value);
  check_transition(value, before);
  assert(fuse_journals_clear(RING) == FUSE_OK);
  assert(fuse_journals_append(RING, &value, sizeof value, &index) == FUSE_OK && index == 1U);
  check_stop();

  assert(fuse_journals_close(RING) == FUSE_OK);
  memset(memory_s + PART_RING * AREA, 0xA5, AREA);
  assert(fuse_journals_open(RING) == FUSE_INVALID);
  for(size_t i = 0; i < AREA; ++i) assert(memory_s[PART_RING * AREA + i] == 0xA5);
  check_stop();
}

/*******************************************************************************
 * @brief  Traverse a wrapped journal in both directions and exercise overwrite protection.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void check_pages(void)
{
  uint32_t data[5];
  size_t sizes[5];
  fuse_journals_page_t page = { .data = data, .capacity = sizeof data, .sizes = sizes, .limit = 5U, .count = 0U, .bytes = 0U };
  fuse_journals_reader_t reader;
  for(unsigned reverse = 0; reverse < 2; ++reverse)
  {
    assert(fuse_journals_reader_begin(RING, reverse != 0U, false, &reader) == FUSE_OK);
    uint64_t expected = reader.next;
    size_t total = 0U;
    do
    {
      assert(fuse_journals_read_many(&reader, &page) == FUSE_OK);
      assert(page.bytes == page.count * sizeof data[0]);
      for(size_t i = 0; i < page.count; ++i)
      {
        assert(sizes[i] == sizeof data[i] && data[i] == expected);
        expected = reverse ? expected - 1U : expected + 1U;
      }
      total += page.count;
    } while(page.count);
    assert(total == reader.last - reader.first + 1U);
    assert(fuse_journals_reader_end(&reader) == FUSE_OK);
  }
  assert(fuse_journals_reader_begin(STOP, false, false, &reader) == FUSE_OK);
  page.capacity = 1U;
  assert(fuse_journals_read_many(&reader, &page) == FUSE_SIZE && !page.count);
  page.capacity = sizeof data;
  assert(fuse_journals_read_many(&reader, &page) == FUSE_OK && page.count == 1U && sizes[0] == 6U);
  assert(!strcmp((char*)data, "hello"));
  assert(fuse_journals_reader_end(&reader) == FUSE_OK);

  fuse_journals_reader_t backwards;
  assert(fuse_journals_reader_begin(RING, true, false, &backwards) == FUSE_OK);
  fuse_journals_reader_t other;
  assert(fuse_journals_reader_begin(RING, false, true, &reader) == FUSE_OK);
  assert(fuse_journals_reader_begin(RING, false, true, &other) == FUSE_BUSY);
  assert(fuse_journals_reader_begin(RING, false, false, &other) == FUSE_OK);
  assert(fuse_journals_clear(RING) == FUSE_BUSY && fuse_journals_close(RING) == FUSE_BUSY);
  uint32_t value = 201U;
  while(value < 250U)
  {
    fuse_status_t status = fuse_journals_append(RING, &value, sizeof value, NULL);
    if(status == FUSE_BUSY) break;
    assert(status == FUSE_OK);
    ++value;
  }
  assert(value < 250U);
  assert(fuse_journals_read_many(&reader, &page) == FUSE_OK && data[0] == reader.first);
  assert(fuse_journals_reader_end(&reader) == FUSE_OK);
  assert(fuse_journals_append(RING, &value, sizeof value, NULL) == FUSE_OK);
  assert(fuse_journals_read_many(&backwards, &page) == FUSE_OK && data[0] == backwards.last);
  assert(fuse_journals_reader_end(&backwards) == FUSE_OK);
  assert(fuse_journals_read_many(&other, &page) == FUSE_ABSENT);
  assert(fuse_journals_reader_end(&other) == FUSE_OK);
}

/*******************************************************************************
 * @brief  Create or reload a persistent test image.
 * @param  argc Argument count.
 * @param  argv Image path and optional restart marker.
 * @return Zero on success.
 ******************************************************************************/
int main(int argc, char** argv)
{
  assert(argc == 2 || argc == 3);
  const bool restart = argc == 3;
  memset(memory_s, 0xFF, sizeof memory_s);
  if(restart)
  {
    FILE* file = fopen(argv[1], "rb");
    assert(file && fread(memory_s, 1, sizeof memory_s, file) == sizeof memory_s);
    fclose(file);
  }
  assert(fuse_journals_open(RING) == FUSE_NOT_READY);
  fuse_journals_config_t bad = config;
  bad.lock = NULL;
  assert(fuse_journals_init(&bad) == FUSE_CONFIG);
  fuse_journal_t duplicates[] = { entries[0], entries[1] };
  bad = config;
  bad.table = duplicates;
  duplicates[1].partition = PART_RING;
  assert(fuse_journals_init(&bad) == FUSE_CONFIG);
  duplicates[1] = entries[1];
  duplicates[1].id = RING;
  assert(fuse_journals_init(&bad) == FUSE_CONFIG);
  duplicates[1] = entries[1];
  duplicates[1].flags = UINT32_MAX;
  assert(fuse_journals_init(&bad) == FUSE_CONFIG);
#ifndef JOURNALS_ONLY
  duplicates[1] = entries[1];
  duplicates[1].partition = PART_KV;
  assert(fuse_journals_init(&bad) == FUSE_CONFIG);
#endif
  assert(fuse_journals_init(&config) == FUSE_OK);
  assert(fuse_journals_count() == 2U && fuse_journals_at(0) == fuse_journals_find(RING));
  assert(fuse_journals_open(3U) == FUSE_UNKNOWN_ID);
  busy_f = true;
  assert(fuse_journals_open(RING) == FUSE_BUSY);
  busy_f = false;
#ifndef JOURNALS_ONLY
  assert(fuse_kv_open(PART_RING) == FUSE_ACCESS);
  assert(fuse_kv_open(PART_KV) == FUSE_OK);
  if(!restart) assert(fuse_kv_write(PART_KV, "key", "abc", 4U) == FUSE_OK);
#endif
  assert(fuse_journals_open(RING) == FUSE_OK);
  assert(fuse_journals_open(STOP) == FUSE_OK);
  assert(fuse_journals_open(STOP) == FUSE_BUSY);
  assert(fuse_journals_init(&config) == FUSE_BUSY);
  if(!restart)
  {
    fuse_journals_info_t info = { .first = 0U, .last = 0U, .count = 0U };
    assert(fuse_journals_get_info(RING, &info) == FUSE_OK && !info.count && !info.first && !info.last);
    assert(fuse_journals_append(RING, "x", 2U, NULL) == FUSE_SIZE);
    assert(fuse_journals_append(STOP, "x", 0U, NULL) == FUSE_SIZE);
    assert(fuse_journals_append(STOP, "x", 81U, NULL) == FUSE_SIZE);
    assert(fuse_journals_append(STOP, "hello", 6U, NULL) == FUSE_OK);
    char text[80];
    memset(text, 'x', sizeof text);
    for(unsigned i = 0; i < 100; ++i)
    {
      fuse_status_t status = fuse_journals_append(STOP, text, sizeof text, NULL);
      if(status == FUSE_FULL) break;
      assert(status == FUSE_OK);
    }
    for(uint32_t i = 1U; i <= 200U; ++i)
    {
      uint64_t index = 0U;
      assert(fuse_journals_append(RING, &i, sizeof i, &index) == FUSE_OK && index == i);
    }
    FILE* file = fopen(argv[1], "wb");
    assert(file && fwrite(memory_s, 1, sizeof memory_s, file) == sizeof memory_s);
    fclose(file);
  }
  check_ring(200U);
  check_stop();
  if(restart) check_faults();
  else check_pages();
#ifndef JOURNALS_ONLY
  char out[4];
  assert(fuse_kv_read(PART_KV, "key", out, sizeof out) == FUSE_OK && !strcmp(out, "abc"));
#endif
  assert(!locked_f);
  puts(restart ? "Journals restart OK" : "Journals OK");
  return 0;
}
