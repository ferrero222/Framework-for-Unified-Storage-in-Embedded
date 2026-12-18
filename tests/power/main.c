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
#include "fuse_settings.h"
#include "fuse_collections.h"
#include "fuse_sensors.h"
#include "fuse_journals.h"
#include "fuse_kv.h"
#include "fal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
#define IS(name) (strcmp(test, name) == 0)

/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
static uint8_t memory_s[2U * AREA];
static FILE* trace_s;
static bool recording_f;
static unsigned images_s;
static unsigned erases_s;
static uint32_t target_s = 2U;
static uint32_t descriptor_s;
static uint16_t sample_s;

FUSE_TABLE(static const fuse_settings_entry_t, badge_fields,
  // ID Key                         Type          Access   Size             Initial               Range (min, max)           Validate  User
  { 0,  "accel_movement_threshold", FUSE_TYPE_U8, FUSE_RW, sizeof(uint8_t), &(const uint8_t){5},  { .integer = { 1, 127 } }, NULL,     NULL },
  { 1,  "accel_impact_threshold",   FUSE_TYPE_U8, FUSE_RW, sizeof(uint8_t), &(const uint8_t){65}, { .integer = { 1, 127 } }, NULL,     NULL }
);

static fuse_settings_config_t badge_config =
{
  .partition = PART_KV,
  .table = badge_fields,
  .count = badge_fields_count,
  .consumers = NULL,
  .consumer_count = 0U,
  .version = 1U,
  .flags = FUSE_SETTINGS_RESET_OLDER_SCHEMA,
  .lock = NULL,
  .unlock = NULL
};

FUSE_TABLE(static const fuse_collection_t, collections,
  { 1U, "item", sizeof(uint32_t), 2U }
);

static const fuse_collections_config_t items_s =
{
  .partition = PART_KV,
  .table = collections,
  .count = collections_count,
  .flags = FUSE_COLLECTIONS_CHECK_ON_OPEN,
  .lock = NULL,
  .unlock = NULL
};

FUSE_TABLE(static const fuse_sensor_slot_t, slots,
  { 1U, "sensor", sizeof descriptor_s, &descriptor_s, sizeof sample_s, &sample_s }
);

static const fuse_sensors_config_t sensors_s =
{
  .partition = PART_KV,
  .table = slots,
  .count = slots_count,
  .flags = FUSE_SENSORS_NONE,
  .validate = NULL,
  .lock = NULL,
  .unlock = NULL
};

static fuse_journal_t ring_s =
{
  .id = 1U,
  .partition = PART_RING,
  .size = sizeof(uint32_t),
  .flags = FUSE_JOURNALS_ROLLOVER | FUSE_JOURNALS_CHECK_ON_OPEN
};

static const fuse_journals_config_t journals_s =
{
  .table = &ring_s,
  .count = 1U,
  .lock = NULL,
  .unlock = NULL
};

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Record the entire NOR before one operation.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void snapshot(void)
{
  if(!recording_f) return;
  assert(fwrite(&target_s, sizeof target_s, 1U, trace_s) == 1U);
  assert(fwrite(memory_s, sizeof memory_s, 1U, trace_s) == 1U);
  ++images_s;
}

/*******************************************************************************
 * @brief  Start a new trace for the operation under test.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void capture(void)
{
  rewind(trace_s);
  images_s = 0U;
  erases_s = 0U;
  recording_f = true;
}

/*******************************************************************************
 * @brief  Read the emulated device.
 * @param  offset Device address.
 * @param  out Destination.
 * @param  size Byte count.
 * @return Bytes read.
 ******************************************************************************/
static int test_read(long offset, uint8_t* out, size_t size)
{
  assert(offset >= 0 && offset + size <= sizeof memory_s);
  memcpy(out, memory_s + offset, size);
  return (int)size;
}

/*******************************************************************************
 * @brief  Program the emulated device.
 * @param  offset Device address.
 * @param  data Source.
 * @param  size Byte count.
 * @return Bytes written.
 ******************************************************************************/
static int test_write(long offset, const uint8_t* data, size_t size)
{
  assert(offset >= 0 && offset + size <= sizeof memory_s);
  snapshot();
  for(size_t i = 0U; i < size; ++i) memory_s[offset + i] &= data[i];
  return (int)size;
}

/*******************************************************************************
 * @brief  Erase one or more sectors.
 * @param  offset Device address.
 * @param  size Byte count.
 * @return Bytes erased.
 ******************************************************************************/
static int test_erase(long offset, size_t size)
{
  assert(offset >= 0 && offset + size <= sizeof memory_s);
  assert(offset % 512 == 0 && size % 512U == 0U);
  for(size_t i = 0U; i < size; i += 512U)
  {
    snapshot();
    memset(memory_s + offset + i, 0xFF, 512U);
    ++erases_s;
  }
  return (int)size;
}

const struct fal_flash_dev test_nor =
{
  .name = "nor",
  .addr = 0U,
  .len = sizeof memory_s,
  .blk_size = 512U,
  .ops = { .init = NULL, .read = test_read, .write = test_write, .erase = test_erase },
  .write_gran = FUSE_WRITE_GRAN
};

/*******************************************************************************
 * @brief  Create a trace or verify one independent cold start.
 * @param  test Scenario name.
 * @param  replay True for a cold start.
 * @return None.
 ******************************************************************************/
static void run_case(const char* test, bool replay)
{
  const uint32_t one = 1U;
  uint32_t out = 0U;
  if(IS("first-kv") || IS("gc") || IS("clear-kv"))
  {
    if(!replay && IS("first-kv")) capture();
    assert(fuse_kv_open(PART_KV) == FUSE_OK);
    if(!IS("first-kv") && !replay)
    {
      assert(fuse_kv_write(PART_KV, "keep", &one, sizeof one) == FUSE_OK);
      assert(fuse_kv_write(PART_KV, "data", &one, sizeof one) == FUSE_OK);
      if(IS("clear-kv"))
      {
        capture();
        assert(fuse_kv_clear(PART_KV) == FUSE_OK);
        return;
      }
      for(target_s = 2U; target_s < 500U; ++target_s)
      {
        capture();
        assert(fuse_kv_write(PART_KV, "data", &target_s, sizeof target_s) == FUSE_OK);
        if(erases_s) return;
      }
      assert(false);
    }
    if(IS("gc"))
    {
      assert(fuse_kv_read(PART_KV, "keep", &out, sizeof out) == FUSE_OK && out == one);
      assert(fuse_kv_read(PART_KV, "data", &out, sizeof out) == FUSE_OK);
      assert(out == target_s || out == target_s - 1U);
    }
    if(replay) assert(fuse_kv_write(PART_KV, "next", &one, sizeof one) == FUSE_OK);
  }
  else if(IS("edit") || IS("schema") || IS("rebuild-kv") || IS("first-settings"))
  {
    uint8_t value = 17U;
    if(IS("rebuild-kv")) badge_config.flags |= FUSE_SETTINGS_REBUILD_CORRUPT;
    if(replay && IS("schema")) badge_config.version = 2U;
    if(!replay && (IS("rebuild-kv") || IS("first-settings"))) capture();
    assert(fuse_settings_init(&badge_config) == FUSE_OK);
    assert(fuse_settings_open(NULL) == FUSE_OK);
    if(replay)
    {
      assert(fuse_settings_get(0U, &value, sizeof value) == FUSE_OK);
      assert(value == 5U || (IS("edit") && value == 17U));
      assert(fuse_settings_get(1U, &value, sizeof value) == FUSE_OK && value == 65U);
    }
    else if(IS("edit") || IS("schema"))
    {
      if(IS("edit")) capture();
      assert(fuse_settings_set(0U, &value, sizeof value) == FUSE_OK);
      if(IS("schema"))
      {
        assert(fuse_settings_close() == FUSE_OK);
        badge_config.version = 2U;
        capture();
        assert(fuse_settings_init(&badge_config) == FUSE_OK);
        assert(fuse_settings_open(NULL) == FUSE_OK);
      }
    }
  }
  else if(IS("add") || IS("remove"))
  {
    assert(fuse_collections_init(&items_s) == FUSE_OK);
    assert(fuse_collections_open() == FUSE_OK);
    if(replay)
    {
      assert(fuse_collections_get(1U, 0U, &out, sizeof out) == FUSE_OK && out == one);
      fuse_status_t status = fuse_collections_get(1U, 1U, &out, sizeof out);
      assert(status == FUSE_ABSENT || (status == FUSE_OK && out == target_s));
      return;
    }
    uint16_t index = 0U;
    assert(fuse_collections_add(1U, &one, sizeof one, &index) == FUSE_OK);
    if(IS("add")) capture();
    assert(fuse_collections_add(1U, &target_s, sizeof target_s, &index) == FUSE_OK);
    if(IS("remove"))
    {
      capture();
      assert(fuse_collections_remove(1U, index) == FUSE_OK);
    }
  }
  else if(IS("sensor"))
  {
    assert(fuse_sensors_init(&sensors_s) == FUSE_OK);
    assert(fuse_sensors_open() == FUSE_OK);
    if(replay)
    {
      assert(fuse_sensors_get(1U, &out, sizeof out) == FUSE_OK);
      assert(out == one || out == target_s);
      return;
    }
    assert(fuse_sensors_set(1U, &one, sizeof one) == FUSE_OK);
    capture();
    assert(fuse_sensors_set(1U, &target_s, sizeof target_s) == FUSE_OK);
  }
  else
  {
    const bool first = IS("first-ts") || IS("rebuild-ts");
    if(IS("rebuild-ts")) ring_s.flags |= FUSE_JOURNALS_REBUILD_CORRUPT;
    if(!replay && first) capture();
    assert(fuse_journals_init(&journals_s) == FUSE_OK);
    assert(fuse_journals_open(1U) == FUSE_OK);
    if(replay)
    {
      fuse_journals_info_t info;
      assert(fuse_journals_get_info(1U, &info) == FUSE_OK);
      if(first) assert(!info.count);
      else if(!IS("clear-ts")) assert(info.last == target_s || info.last == target_s - 1U);
      for(size_t i = 0U; i < info.count; ++i)
      {
        assert(fuse_journals_read(1U, info.first + i, &out, sizeof out, NULL) == FUSE_OK);
        assert(out == info.first + i);
      }
      assert(fuse_journals_append(1U, &one, sizeof one, NULL) == FUSE_OK);
      return;
    }
    if(first) return;
    assert(fuse_journals_append(1U, &one, sizeof one, NULL) == FUSE_OK);
    if(IS("clear-ts"))
    {
      capture();
      assert(fuse_journals_clear(1U) == FUSE_OK);
      return;
    }
    for(target_s = 2U; target_s < 500U; ++target_s)
    {
      capture();
      assert(fuse_journals_append(1U, &target_s, sizeof target_s, NULL) == FUSE_OK);
      if(IS("append") || erases_s) return;
    }
    assert(false);
  }
}

/*******************************************************************************
 * @brief  Save snapshots or load one snapshot into a fresh process.
 * @param  argc Argument count.
 * @param  argv Case, file and optional snapshot index.
 * @return Zero on success.
 ******************************************************************************/
int main(int argc, char** argv)
{
  assert(argc == 3 || argc == 4);
  const bool replay = argc == 4;
  trace_s = fopen(argv[2], replay ? "rb" : "wb");
  assert(trace_s);
  if(replay)
  {
    long offset = atol(argv[3]) * (sizeof target_s + sizeof memory_s);
    assert(fseek(trace_s, offset, SEEK_SET) == 0);
    assert(fread(&target_s, sizeof target_s, 1U, trace_s) == 1U);
    assert(fread(memory_s, sizeof memory_s, 1U, trace_s) == 1U);
  }
  else memset(memory_s, strncmp(argv[1], "rebuild", 7U) == 0 ? 0xA5 : 0xFF, sizeof memory_s);
  run_case(argv[1], replay);
  if(!replay)
  {
    snapshot();
    assert(images_s > 1U);
    printf("%u\n", images_s);
  }
  assert(fclose(trace_s) == 0);
  return 0;
}
