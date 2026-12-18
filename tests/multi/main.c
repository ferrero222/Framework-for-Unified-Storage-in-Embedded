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
#if FUSE_USE_SETTINGS
#include "fuse_settings.h"
#endif
#include "fal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
typedef struct
{
  uint8_t bytes[16384];
  size_t changes;
  bool fail_f;
} test_flash_t;

/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
/*******************************************************************************
 * Local function prototypes
 ******************************************************************************/
static int test_internal_read(long offset, uint8_t* out, size_t size);
static int test_internal_write(long offset, const uint8_t* in, size_t size);
static int test_internal_erase(long offset, size_t size);
static int test_external_read(long offset, uint8_t* out, size_t size);
static int test_external_write(long offset, const uint8_t* in, size_t size);
static int test_external_erase(long offset, size_t size);

/*******************************************************************************
 * FAL device descriptors
 ******************************************************************************/
const struct fal_flash_dev test_internal_g =
{
  .name = "internal",
  .addr = 0U,
  .len = 16384U,
  .blk_size = 4096U,
  .write_gran = 32U,
  .ops = { .init = NULL, .read = test_internal_read, .write = test_internal_write, .erase = test_internal_erase }
};

const struct fal_flash_dev test_external_g =
{
  .name = "external",
  .addr = 0U,
  .len = 16384U,
  .blk_size = 2048U,
  .write_gran = 8U,
  .ops = { .init = NULL, .read = test_external_read, .write = test_external_write, .erase = test_external_erase }
};

/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
static test_flash_t test_internal_s = { .bytes = {0}, .changes = 0U, .fail_f = false };
static test_flash_t test_external_s = { .bytes = {0}, .changes = 0U, .fail_f = false };
static bool test_locked_f;
static bool test_busy_f;

#if FUSE_USE_SETTINGS
FUSE_TABLE(static const fuse_settings_entry_t, test_table_s,
  // ID Key    Type          Access   Size             Initial              Range (min, max)         Validate  User
  { 1,  "key", FUSE_TYPE_U8, FUSE_RW, sizeof(uint8_t), &(const uint8_t){3}, { .integer = { 1, 8 } }, NULL,     NULL }
);

static bool test_settings_lock(void);
static void test_settings_unlock(void);
static bool settings_locked_f = false;
static bool settings_busy_f = false;

static const fuse_settings_config_t test_config_s =
{
  .partition = FUSE_PART_CONFIG,
  .table = test_table_s,
  .count = test_table_s_count,
  .consumers = NULL,
  .consumer_count = 0U,
  .version = 1U,
  .flags = FUSE_SETTINGS_NONE,
  .lock = test_settings_lock,
  .unlock = test_settings_unlock
};
#endif

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
#if FUSE_USE_SETTINGS
/*******************************************************************************
 * @brief  Verify that Settings locks before shared storage.
 * @param  None.
 * @return False when Settings is busy.
 ******************************************************************************/
static bool test_settings_lock(void)
{
  assert(!test_locked_f && !settings_locked_f);
  if(settings_busy_f) return false;
  settings_locked_f = true;
  return true;
}

/*******************************************************************************
 * @brief  Verify reverse release order on success and failure.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void test_settings_unlock(void)
{
  assert(settings_locked_f && !test_locked_f);
  settings_locked_f = false;
}
#endif

/*******************************************************************************
 * @brief  Acquire the shared nonrecursive storage lock.
 * @param  None.
 * @return False during a simulated lock failure.
 ******************************************************************************/
static bool test_lock(void)
{
  assert(!test_locked_f);
  if(test_busy_f) return false;
  test_locked_f = true;
  return true;
}

/*******************************************************************************
 * @brief  Release the shared storage lock.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void test_unlock(void)
{
  assert(test_locked_f);
  test_locked_f = false;
}

/*******************************************************************************
 * @brief  Read simulated flash under the storage lock.
 * @param  ctx Emulated device.
 * @param  offset Device-relative address.
 * @param  out Destination buffer.
 * @param  size Byte count.
 * @return Transferred bytes or a simulated error.
 ******************************************************************************/
static int test_read(test_flash_t* ctx, long offset, uint8_t* out, size_t size)
{
  assert(test_locked_f && offset >= 0 && (size_t)offset + size <= sizeof ctx->bytes);
  if(ctx->fail_f) return -1;
  memcpy(out, ctx->bytes + offset, size);
  return (int)size;
}

/*******************************************************************************
 * @brief  Program simulated flash under the storage lock.
 * @param  ctx Emulated device.
 * @param  offset Device-relative address.
 * @param  in Source buffer.
 * @param  size Byte count.
 * @return Transferred bytes or a simulated error.
 ******************************************************************************/
static int test_write(test_flash_t* ctx, long offset, const uint8_t* in, size_t size)
{
  assert(test_locked_f && offset >= 0 && (size_t)offset + size <= sizeof ctx->bytes);
  ++ctx->changes;
  for(size_t i = 0; i < size; ++i) ctx->bytes[offset + i] &= in[i];
  return (int)size;
}

/*******************************************************************************
 * @brief  Erase simulated flash under the storage lock.
 * @param  ctx Emulated device.
 * @param  offset Device-relative address.
 * @param  size Byte count.
 * @return Transferred bytes or a simulated error.
 ******************************************************************************/
static int test_erase(test_flash_t* ctx, long offset, size_t size)
{
  assert(test_locked_f && offset >= 0 && (size_t)offset + size <= sizeof ctx->bytes);
  ++ctx->changes;
  memset(ctx->bytes + offset, 0xff, size);
  return (int)size;
}

/*******************************************************************************
 * @brief  Exercise independent handles, shared storage and map validation.
 * @param  None.
 * @return Zero on success. An assertion stops the test on failure.
 ******************************************************************************/
int main(void)
{
  memset(test_internal_s.bytes, 0xff, sizeof test_internal_s.bytes);
  memset(test_external_s.bytes, 0xff, sizeof test_external_s.bytes);
  assert(fuse_core_set_lock(test_lock, test_unlock) == FUSE_OK);
#if FUSE_USE_SETTINGS
  assert(fuse_settings_init(&test_config_s) == FUSE_OK);
#endif
#ifdef OVERLAP
  assert(fuse_core_init() == FUSE_CONFIG);
  assert(fuse_kv_open(FUSE_PART_ARCHIVE) == FUSE_CONFIG);
  assert(fuse_settings_open(NULL) == FUSE_CONFIG);
  assert(!test_internal_s.changes && !test_external_s.changes && !test_locked_f);
  puts("PASS invalid map rejected before writes");
#else
  uint8_t value;
  assert(fuse_core_init() == FUSE_OK);
  assert(fuse_kv_open(FUSE_PART_COUNT) == FUSE_ARGUMENT);
  assert(fuse_kv_open_safe(FUSE_PART_DFU) == FUSE_EMPTY);
  assert(!test_internal_s.changes && !test_external_s.changes);
#if FUSE_USE_SETTINGS
  // Move Settings to the other device and confirm the old partition is released.
  fuse_settings_config_t alternate = test_config_s;
  alternate.partition = FUSE_PART_RAW;
  assert(fuse_settings_init(&alternate) == FUSE_CONFIG);
  assert(fuse_kv_clear(FUSE_PART_CONFIG) == FUSE_ACCESS);
  assert(fuse_kv_remove(FUSE_PART_CONFIG, "key") == FUSE_ACCESS);
  alternate.partition = FUSE_PART_ARCHIVE;
  assert(fuse_settings_init(&alternate) == FUSE_OK);
  assert(fuse_kv_open_safe(FUSE_PART_CONFIG) == FUSE_EMPTY);
  assert(fuse_kv_open(FUSE_PART_ARCHIVE) == FUSE_ACCESS);
  assert(fuse_settings_open(NULL) == FUSE_OK);
  assert(test_external_s.changes && !test_internal_s.changes);
  assert(fuse_settings_init(&test_config_s) == FUSE_BUSY);
  assert(fuse_settings_close() == FUSE_OK);
  assert(fuse_settings_init(&test_config_s) == FUSE_OK);
#endif
  assert(fuse_kv_open(FUSE_PART_DFU) == FUSE_OK);
  assert(fuse_kv_open(FUSE_PART_DFU) == FUSE_BUSY);
#if FUSE_USE_SETTINGS
  alternate.partition = FUSE_PART_DFU;
  assert(fuse_settings_init(&alternate) == FUSE_BUSY);
  assert(fuse_kv_open(FUSE_PART_CONFIG) == FUSE_ACCESS);
  assert(fuse_settings_find(1U) == &test_table_s[0]);
#endif
  assert(fuse_kv_open(FUSE_PART_ARCHIVE) == FUSE_OK);
  assert(fuse_kv_write(FUSE_PART_DFU, "key", &(uint8_t){42}, 1) == FUSE_OK);
  assert(fuse_kv_write(FUSE_PART_ARCHIVE, "key", &(uint8_t){99}, 1) == FUSE_OK);
  size_t changes = test_external_s.changes;
  assert(fuse_kv_write(FUSE_PART_ARCHIVE, "key", &(uint8_t){99}, 1) == FUSE_OK);
  assert(fuse_kv_write(FUSE_PART_ARCHIVE, "key", test_external_s.bytes, FUSE_KV_MAX_VALUE + 1) == FUSE_SIZE);
  assert(test_external_s.changes == changes);
#if FUSE_USE_SETTINGS
  assert(fuse_kv_open(FUSE_PART_CONFIG) == FUSE_ACCESS);
  assert(fuse_settings_open(NULL) == FUSE_OK);
  assert(fuse_kv_write(FUSE_PART_CONFIG, "key", &(uint8_t){42}, 1) == FUSE_ACCESS);
  assert(fuse_kv_close(FUSE_PART_CONFIG) == FUSE_ACCESS);
  settings_busy_f = true;
  assert(fuse_settings_get(1, &value, 1) == FUSE_BUSY);
  assert(fuse_kv_read(FUSE_PART_ARCHIVE, "key", &value, 1) == FUSE_OK && value == 99);
  settings_busy_f = false;

  test_busy_f = true;
  assert(fuse_settings_get(1, &value, 1) == FUSE_BUSY);
  assert(!settings_locked_f && !test_locked_f);
  test_busy_f = false;
  assert(fuse_settings_get(1, &value, 1) == FUSE_OK && value == 3);
  assert(fuse_settings_set(1, &(uint8_t){7}, 1) == FUSE_OK);
#else
  assert(fuse_kv_open(FUSE_PART_CONFIG) == FUSE_OK);
  assert(fuse_kv_write(FUSE_PART_CONFIG, "key", &(uint8_t){7}, 1) == FUSE_OK);
#endif
  test_busy_f = true;
  assert(fuse_kv_close(FUSE_PART_ARCHIVE) == FUSE_BUSY);
  test_busy_f = false;
  assert(fuse_kv_read(FUSE_PART_ARCHIVE, "key", &value, 1) == FUSE_OK && value == 99);
  assert(fuse_kv_close(FUSE_PART_DFU) == FUSE_OK);
  assert(fuse_kv_read(FUSE_PART_DFU, "key", &value, 1) == FUSE_NOT_READY);
  size_t before = test_internal_s.changes;
  assert(fuse_kv_open_safe(FUSE_PART_DFU) == FUSE_OK);
  assert(fuse_kv_write(FUSE_PART_DFU, "key", &(uint8_t){8}, 1) == FUSE_ACCESS);
  assert(fuse_kv_read(FUSE_PART_DFU, "key", &value, 1) == FUSE_OK && value == 42);
  assert(before == test_internal_s.changes);
  test_external_s.fail_f = true;
  assert(fuse_kv_read(FUSE_PART_ARCHIVE, "key", &value, 1) == FUSE_IO);
  assert(fuse_kv_close(FUSE_PART_ARCHIVE) == FUSE_OK);
  assert(fuse_kv_read(FUSE_PART_DFU, "key", &value, 1) == FUSE_OK && value == 42);
  assert(fuse_kv_close(FUSE_PART_DFU) == FUSE_OK);
#if FUSE_USE_SETTINGS
  assert(fuse_settings_close() == FUSE_OK);
  assert(fuse_settings_open(NULL) == FUSE_OK);
  assert(fuse_settings_get(1, &value, 1) == FUSE_OK && value == 7);
  assert(fuse_settings_close() == FUSE_OK);

  // Explicit rebuild must erase only the damaged settings partition.
  fuse_settings_config_t repair = test_config_s;
  repair.flags |= FUSE_SETTINGS_REBUILD_CORRUPT;
  memset(test_internal_s.bytes + TEST_OFFSET, 0, 8192);
  fuse_settings_report_t report =
  {
    .state = FUSE_SETTINGS_CLOSED,
    .status = FUSE_NOT_READY,
    .created = false,
    .rebuilt = false,
    .schema_written = false,
    .repaired = false,
    .restored = 0U,
    .recovered = false
  };
  assert(fuse_settings_init(&repair) == FUSE_OK);
  assert(fuse_settings_open(&report) == FUSE_OK && report.rebuilt);
  assert(fuse_settings_close() == FUSE_OK);
  assert(fuse_kv_open_safe(FUSE_PART_DFU) == FUSE_OK);
  assert(fuse_kv_read(FUSE_PART_DFU, "key", &value, 1) == FUSE_OK && value == 42);
  assert(fuse_kv_close(FUSE_PART_DFU) == FUSE_OK);
#else
  assert(fuse_kv_read(FUSE_PART_CONFIG, "key", &value, 1) == FUSE_OK && value == 7);
  assert(fuse_kv_close(FUSE_PART_CONFIG) == FUSE_OK);
#endif
  test_external_s.fail_f = false;
  memset(test_external_s.bytes, 0, 8192);
  before = test_external_s.changes;
  assert(fuse_kv_open(FUSE_PART_ARCHIVE) == FUSE_NEEDS_RECOVERY);
  assert(before == test_external_s.changes && !test_locked_f);
  printf("PASS four partitions, two devices, settings=%d, read-only, I/O isolation\n", FUSE_USE_SETTINGS);
#endif
  return 0;
}

/*******************************************************************************
 * Context wrappers
 ******************************************************************************/
static int test_internal_read(long offset, uint8_t* out, size_t size) { return test_read(&test_internal_s, offset, out, size); }
static int test_internal_write(long offset, const uint8_t* in, size_t size) { return test_write(&test_internal_s, offset, in, size); }
static int test_internal_erase(long offset, size_t size) { return test_erase(&test_internal_s, offset, size); }
static int test_external_read(long offset, uint8_t* out, size_t size) { return test_read(&test_external_s, offset, out, size); }
static int test_external_write(long offset, const uint8_t* in, size_t size) { return test_write(&test_external_s, offset, in, size); }
static int test_external_erase(long offset, size_t size) { return test_erase(&test_external_s, offset, size); }
