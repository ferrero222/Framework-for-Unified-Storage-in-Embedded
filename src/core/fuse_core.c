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
#include "fuse_log.h"
#include "fuse_core_internal.h"
#include <limits.h>
#include <string.h>

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
#define FUSE_SCAN_WORDS 32U
#define FUSE_PART_TYPE(id, type, name, device, offset, size) [id] = type,

/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
typedef struct
{
  const fuse_partition_type_t* types;
  const struct fal_partition* table;
  bool (*lock)(void);
  void (*unlock)(void);
} fuse_core_ctx_t;

/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
static const fuse_partition_type_t types_s[] = { FUSE_PART_TABLE(FUSE_PART_TYPE) };
static fuse_core_ctx_t fuse_core_ctx_s =
{
  .types = types_s,
  .table = NULL,
  .lock = NULL,
  .unlock = NULL
};

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * Device and partition checks
 ******************************************************************************/
/*******************************************************************************
 * @brief  Map a partition ID to its zero-based position among partitions of one type.
 * @param  ctx Shared core context.
 * @param  id Application partition ID.
 * @param  type Required storage type.
 * @return Compact pool index or FUSE_PART_COUNT for an invalid ID or wrong type.
 ******************************************************************************/
static size_t fuse_core_slot_ctx(const fuse_core_ctx_t* ctx, fuse_partition_t id, fuse_partition_type_t type)
{
  if((unsigned)id >= FUSE_PART_COUNT || ctx->types[id] != type) return FUSE_PART_COUNT;
  size_t slot = 0U;
  for(size_t i = 0; i < (size_t)id; ++i)
  {
    if(ctx->types[i] == type) ++slot;
  }
  return slot;
}

/*******************************************************************************
 * @brief  Validate the device descriptors before FAL calls the board drivers.
 * @param  None.
 * @return True for unique devices with compatible geometry and operations.
 ******************************************************************************/
static bool fuse_core_devices_valid(void)
{
  static const struct fal_flash_dev* const devices[] = FAL_FLASH_DEV_TABLE;
  const size_t count = sizeof devices / sizeof devices[0];

  for(size_t i = 0; i < count; ++i)
  {
    const struct fal_flash_dev* device = devices[i];
    if(!device || !device->name[0]) return false;
    if(!memchr(device->name, 0, sizeof device->name)) return false;
    if(!device->ops.read || !device->ops.write || !device->ops.erase) return false;
    if(!device->len || device->len > LONG_MAX) return false;
    if(!device->blk_size || (device->blk_size & (device->blk_size - 1U))) return false;
    if(!device->write_gran || (device->write_gran & (device->write_gran - 1U))) return false;
    for(size_t j = 0; j < i; ++j)
    {
      if(!strcmp(devices[j]->name, device->name)) return false;
    }
  }
  return true;
}

/*******************************************************************************
 * @brief  Validate both FAL names and the complete byte range before mounting.
 * @param  part Entry from the static FAL partition table.
 * @param  type Storage type declared in the application table.
 * @return True if the partition fits and has enough usable erase blocks.
 ******************************************************************************/
static bool fuse_core_partition_valid(const struct fal_partition* part, fuse_partition_type_t type)
{
  if(!part->name[0] || !memchr(part->name, 0, sizeof part->name)) return false;
  if(!part->flash_name[0] || !memchr(part->flash_name, 0, sizeof part->flash_name)) return false;
  const struct fal_flash_dev* device = fal_flash_device_find(part->flash_name);
  if(!device || part->offset < 0 || part->len > INT_MAX) return false;
  const size_t start = (size_t)part->offset;
  const size_t sector = device->blk_size;
  if(start > device->len || part->len > device->len - start) return false;
  if(start % sector || part->len % sector) return false;
  if(type == FUSE_RAW) return part->len >= sector && device->write_gran <= sector * (uint64_t)CHAR_BIT;
  if(type != FUSE_KV && type != FUSE_TS) return false;
  if(part->len / sector < 2U) return false;
  #if FUSE_KV_MAX_VALUE || FUSE_USE_JOURNALS
  if(FDB_WRITE_GRAN % device->write_gran) return false;
  #endif
  #if FUSE_KV_MAX_VALUE
  if(type == FUSE_KV && sector <= FUSE_KV_RESERVE) return false;
  #endif
  return true;
}

/*******************************************************************************
 * @brief  Check all partition bounds and reject overlapping windows on the same device.
 * @param  types Storage types in configuration order.
 * @param  table FAL entries in configuration order.
 * @return True for a valid storage map.
 ******************************************************************************/
static bool fuse_core_map_valid(const fuse_partition_type_t* types, const struct fal_partition* table)
{
  for(size_t i = 0; i < FUSE_PART_COUNT; ++i)
  {
    const struct fal_partition* part = &table[i];
    if(!fuse_core_partition_valid(part, types[i])) return false;
    const size_t start = (size_t)part->offset;
    const size_t end = start + part->len;
    for(size_t j = 0; j < i; ++j)
    {
      const struct fal_partition* previous = &table[j];
      if(!strcmp(part->name, previous->name)) return false;
      if(strcmp(part->flash_name, previous->flash_name)) continue;

      const size_t previous_start = (size_t)previous->offset;
      const size_t previous_end = previous_start + previous->len;
      if(start < previous_end && previous_start < end) return false;
    }
  }
  return true;
}

/*******************************************************************************
 * Initialization and shared access
 ******************************************************************************/
/*******************************************************************************
 * @brief  Cache the immutable map only after every entry has passed validation.
 * @param  ctx Shared core context.
 * @return FUSE_OK, FUSE_CONFIG or FUSE_IO.
 ******************************************************************************/
static fuse_status_t fuse_core_prepare(fuse_core_ctx_t* ctx)
{
  if(ctx->table) return FUSE_OK;
  if(!fuse_core_devices_valid()) return FUSE_CONFIG;
  int result = fal_init();
  if(result < 0)
  {
    FUSE_LOGE("Core", "FAL initialization failed");
    return FUSE_IO;
  }
  if(result != FUSE_PART_COUNT) return FUSE_CONFIG;
  size_t count;
  const struct fal_partition* table = fal_get_partition_table(&count);
  if(!table || count != FUSE_PART_COUNT || !fuse_core_map_valid(ctx->types, table)) return FUSE_CONFIG;
  ctx->table = table;
  FUSE_LOGI("Core", "Initialized %u partitions", (unsigned)count);
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Register one shared storage lock before concurrent access.
 * @param  ctx Shared core context.
 * @param  lock Optional acquisition callback.
 * @param  unlock Matching release callback.
 * @return FUSE_CONFIG for an incomplete or conflicting pair, otherwise FUSE_OK.
 ******************************************************************************/
static fuse_status_t fuse_core_set_lock_ctx(fuse_core_ctx_t* ctx, bool (*lock)(void), void (*unlock)(void))
{
  if((lock == NULL) != (unlock == NULL)) return FUSE_CONFIG;
  if(!lock) return FUSE_OK;
  if(ctx->lock && (ctx->lock != lock || ctx->unlock != unlock)) return FUSE_CONFIG;
  ctx->lock = lock;
  ctx->unlock = unlock;
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Initialize FAL and validate the complete partition map without mounting a DB.
 * @param  ctx Shared core context.
 * @return FUSE_BUSY if locked, otherwise the map validation result.
 ******************************************************************************/
static fuse_status_t fuse_core_init_ctx(fuse_core_ctx_t* ctx)
{
  if(!fuse_core_enter()) return FUSE_BUSY;
  fuse_status_t status = fuse_core_prepare(ctx);
  fuse_core_leave();
  return status;
}

/*******************************************************************************
 * @brief  Resolve a partition while holding the storage lock.
 * @param  ctx Shared core context.
 * @param  id Partition ID from fuse_partition_t.
 * @param  part Receives the validated FAL entry.
 * @param  sector Receives the erase size in bytes.
 * @return FUSE_OK or an initialization error.
 ******************************************************************************/
static fuse_status_t fuse_core_resolve_ctx(fuse_core_ctx_t* ctx, fuse_partition_t id, const struct fal_partition** part, size_t* sector)
{
  if((unsigned)id >= FUSE_PART_COUNT || !part || !sector) return FUSE_ARGUMENT;
  fuse_status_t status = fuse_core_prepare(ctx);
  if(status != FUSE_OK) return status;
  *part = &ctx->table[id];
  *sector = fal_flash_device_find((*part)->flash_name)->blk_size;
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Read the entire partition before authorizing creation or recovery.
 * @param  part FAL partition descriptor.
 * @return FUSE_EMPTY for erased memory, FUSE_INVALID for data or FUSE_IO on read failure.
 ******************************************************************************/
fuse_status_t fuse_core_scan(const struct fal_partition* part)
{
  uint32_t words[FUSE_SCAN_WORDS];
  bool blank_f = true;
  for(size_t offset = 0; offset < part->len; offset += sizeof words)
  {
    size_t length = part->len - offset;
    if(length > sizeof words) length = sizeof words;
    if(fal_partition_read(part, offset, (uint8_t*)words, length) != (int)length) return FUSE_IO;
    const uint8_t* bytes = (const uint8_t*)words;
    for(size_t i = 0; i < length; ++i)
    {
      if(bytes[i] != UINT8_MAX) blank_f = false;
    }
  }
  return blank_f ? FUSE_EMPTY : FUSE_INVALID;
}

/*******************************************************************************
 * @brief  Reset the diagnostics for one mount attempt.
 * @param  None.
 * @return An empty report with FUSE_OK status.
 ******************************************************************************/
fuse_storage_report_t fuse_core_report(void)
{
  const fuse_storage_report_t report =
  {
    .status = FUSE_OK,
    .created = false,
    .recovered = false,
    .rebuilt = false,
    .repaired = 0U,
    .removed = 0U,
    .skipped = 0U
  };
  return report;
}

/*******************************************************************************
 * @brief  Distinguish interrupted creation from damage before formatting.
 * @param  part Resolved partition under the storage lock.
 * @param  header Accepts only a fresh header or an exact prefix of its writes.
 * @param  rebuild Explicit permission to discard unrecognized contents.
 * @param  report Receives the selected recovery path.
 * @return FUSE_OK, FUSE_NEEDS_RECOVERY, FUSE_IO or FUSE_VERIFY.
 ******************************************************************************/
fuse_status_t fuse_core_prepare_format(const struct fal_partition* part, fuse_empty_header_t header, bool rebuild, fuse_storage_report_t* report)
{
  const size_t sector = fal_flash_device_find(part->flash_name)->blk_size;
  uint8_t bytes[FUSE_SCAN_WORDS * sizeof(uint32_t)];
  bool partial = false;
  bool damaged = false;
  for(size_t offset = 0U; offset < part->len;)
  {
    size_t length = sector - offset % sector;
    if(length > sizeof bytes) length = sizeof bytes;
    if(fal_partition_read(part, offset, bytes, length) != (int)length) return FUSE_IO;
    for(size_t i = 0; i < length; ++i)
    {
      if(bytes[i] == UINT8_MAX) continue;
      if(offset % sector == 0U && header(bytes, length)) partial = true;
      else damaged = true;
      break;
    }
    offset += length;
  }
  if(damaged && !rebuild)
  {
    FUSE_LOGE("Core", "Recovery required for '%s', erase disabled", part->name);
    return FUSE_NEEDS_RECOVERY;
  }
  if(damaged || partial)
  {
    FUSE_LOGW("Core", "%s '%s'", damaged ? "Rebuilding damaged partition" : "Resuming format of", part->name);
    if(fal_partition_erase_all(part) != (int)part->len) return FUSE_IO;
    fuse_status_t status = fuse_core_scan(part);
    if(status != FUSE_EMPTY) return status == FUSE_IO ? status : FUSE_VERIFY;
    report->rebuilt = damaged;
    report->recovered = true;
  }
  return FUSE_OK;
}

/*******************************************************************************
 * Context wrappers
 ******************************************************************************/
size_t fuse_core_slot(fuse_partition_t id, fuse_partition_type_t type) { return fuse_core_slot_ctx(&fuse_core_ctx_s, id, type); }
fuse_status_t fuse_core_set_lock(bool (*lock)(void), void (*unlock)(void)) { return fuse_core_set_lock_ctx(&fuse_core_ctx_s, lock, unlock); }
fuse_status_t fuse_core_init(void) { return fuse_core_init_ctx(&fuse_core_ctx_s); }
bool fuse_core_enter(void) { return !fuse_core_ctx_s.lock || fuse_core_ctx_s.lock(); }
void fuse_core_leave(void) { if(fuse_core_ctx_s.unlock) fuse_core_ctx_s.unlock(); }
fuse_status_t fuse_core_resolve(fuse_partition_t id, const struct fal_partition** part, size_t* sector) { return fuse_core_resolve_ctx(&fuse_core_ctx_s, id, part, sector); }
