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
#include "fuse_cfg.h"

#if FUSE_USE_COLLECTIONS

#include "fuse_collections.h"
#include "fuse_kv_internal.h"
#include <string.h>

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
#define FUSE_INDEX_DIGITS 5U // All decimal digits of a uint16_t index.

/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
typedef struct
{
  const fuse_collections_config_t* config;
  fuse_kv_ctx_t* store;
} fuse_collections_ctx_t;

/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
static fuse_collections_ctx_t collections_s =
{
  .config = NULL,
  .store = NULL
};

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Look up a descriptor by its application ID.
 * @param  ctx Module context.
 * @param  id Application ID.
 * @return Descriptor or NULL if unbound or unknown.
 ******************************************************************************/
static const fuse_collection_t* fuse_collections_find_ctx(const fuse_collections_ctx_t* ctx, fuse_id_t id)
{
  if(!ctx->config) return NULL;
  for(size_t i = 0; i < ctx->config->count; ++i)
  {
    if(ctx->config->table[i].id == id) return &ctx->config->table[i];
  }
  return NULL;
}

/*******************************************************************************
 * @brief  Count declared table entries.
 * @param  ctx Module context.
 * @return Entry count or zero before binding.
 ******************************************************************************/
static size_t fuse_collections_count_ctx(const fuse_collections_ctx_t* ctx)
{
  return ctx->config ? ctx->config->count : 0U;
}

/*******************************************************************************
 * @brief  Look up a descriptor by table position.
 * @param  ctx Module context.
 * @param  index Zero-based table position.
 * @return Descriptor or NULL for an invalid position.
 ******************************************************************************/
static const fuse_collection_t* fuse_collections_at_ctx(const fuse_collections_ctx_t* ctx, size_t index)
{
  return index < fuse_collections_count_ctx(ctx) ? &ctx->config->table[index] : NULL;
}

/*******************************************************************************
 * @brief  Lock the module before the shared storage.
 * @param  ctx Bound module context.
 * @return FUSE_OK, FUSE_NOT_READY or FUSE_BUSY. Failure holds no lock.
 ******************************************************************************/
static fuse_status_t fuse_collections_enter(const fuse_collections_ctx_t* ctx)
{
  if(!ctx->config) return FUSE_NOT_READY;
  if(ctx->config->lock && !ctx->config->lock()) return FUSE_BUSY;
  if(fuse_core_enter()) return FUSE_OK;
  if(ctx->config->unlock) ctx->config->unlock();
  return FUSE_BUSY;
}

/*******************************************************************************
 * @brief  Release storage and module locks in reverse order.
 * @param  ctx Locked module context.
 * @return None.
 ******************************************************************************/
static void fuse_collections_leave(const fuse_collections_ctx_t* ctx)
{
  fuse_core_leave();
  if(ctx->config->unlock) ctx->config->unlock();
}

/*******************************************************************************
 * @brief  Append a fixed-width decimal index without printf.
 * @param  entry Validated descriptor.
 * @param  index Item index.
 * @param  key Destination of FDB_KV_NAME_MAX bytes.
 * @return None.
 ******************************************************************************/
static void fuse_collections_key(const fuse_collection_t* entry, uint16_t index, char* key)
{
  const size_t prefix = strlen(entry->key);
  memcpy(key, entry->key, prefix);
  key[prefix] = '.';
  for(size_t i = FUSE_INDEX_DIGITS; i > 0U; --i)
  {
    key[prefix + i] = (char)('0' + index % 10U);
    index /= 10U;
  }
  key[prefix + FUSE_INDEX_DIGITS + 1U] = 0;
}

/*******************************************************************************
 * @brief  Check item limits, unambiguous keys and paired callbacks before binding.
 * @param  ctx Module context.
 * @param  config Application configuration.
 * @return FUSE_OK or a configuration, argument or ownership error.
 ******************************************************************************/
static fuse_status_t fuse_collections_init_ctx(fuse_collections_ctx_t* ctx, const fuse_collections_config_t* config)
{
  if(!config) return FUSE_ARGUMENT;
  const uint32_t supported = FUSE_COLLECTIONS_REBUILD_CORRUPT | FUSE_COLLECTIONS_CHECK_ON_OPEN | FUSE_COLLECTIONS_REMOVE_INVALID;
  if(config->flags & ~supported) return FUSE_CONFIG;
  if(!config->table || !config->count || (config->lock == NULL) != (config->unlock == NULL)) return FUSE_CONFIG;
  for(size_t i = 0; i < config->count; ++i)
  {
    const fuse_collection_t* entry = &config->table[i];
    if(!entry->capacity || !entry->size || entry->size > FUSE_KV_MAX_VALUE) return FUSE_CONFIG;
    if(!fuse_kv_key_valid(entry->key) || strlen(entry->key) + 1U + FUSE_INDEX_DIGITS >= FDB_KV_NAME_MAX) return FUSE_CONFIG;
    for(size_t j = 0; j < i; ++j)
    {
      const fuse_collection_t* other = &config->table[j];
      if(entry->id == other->id || !strcmp(entry->key, other->key)) return FUSE_CONFIG;
    }
  }

  fuse_status_t status = fuse_kv_bind(config->partition, &ctx->store);
  if(status == FUSE_OK) ctx->config = config;
  return status;
}

/*******************************************************************************
 * @brief  Budget all declared items plus a spare erase sector before mounting.
 * @param  config Static collection table.
 * @param  part Resolved partition.
 * @param  sector Erase sector size.
 * @return True if the complete table fits in table order.
 ******************************************************************************/
static bool fuse_collections_fits(const fuse_collections_config_t* config, const struct fal_partition* part, size_t sector)
{
  const size_t capacity = sector - FUSE_KV_RESERVE;
  fuse_kv_budget_t budget = { .capacity = capacity, .remaining = capacity, .used = 1U };
  char key[FDB_KV_NAME_MAX];
  for(size_t i = 0; i < config->count; ++i)
  {
    const fuse_collection_t* entry = &config->table[i];
    fuse_collections_key(entry, 0U, key);
    for(size_t j = 0; j < entry->capacity; ++j)
    {
      if(!fuse_kv_budget_record(&budget, key, entry->size) || budget.used >= part->len / sector) return false;
    }
  }
  return true;
}

/*******************************************************************************
 * @brief  Verify all record sizes before an optional second pass for removal.
 * @param  ctx Locked collection context.
 * @param  remove True for the second, destructive pass.
 * @param  report Count invalid and deleted items.
 * @return FUSE_OK, FUSE_INVALID or a storage error.
 ******************************************************************************/
static fuse_status_t fuse_collections_scan(const fuse_collections_ctx_t* ctx, bool remove, fuse_storage_report_t* report)
{
  char key[FDB_KV_NAME_MAX];
  for(size_t i = 0; i < ctx->config->count; ++i)
  {
    const fuse_collection_t* entry = &ctx->config->table[i];
    for(uint16_t index = 0; index < entry->capacity; ++index)
    {
      fuse_collections_key(entry, index, key);
      fuse_status_t status = fuse_kv_check_locked(ctx->store, key, entry->size);
      if(status == FUSE_OK || status == FUSE_ABSENT) continue;
      if(status != FUSE_INVALID) return status;
      if(!remove)
      {
        FUSE_LOGW("Collections", "Invalid record '%s'", key);
        ++report->skipped;
        continue;
      }
      status = fuse_kv_delete_locked(ctx->store, key);
      if(status != FUSE_OK) return status;
      ++report->removed;
      FUSE_LOGW("Collections", "Removed record '%s'", key);
      --report->skipped;
      report->recovered = true;
    }
  }
  return report->skipped ? FUSE_INVALID : FUSE_OK;
}

/*******************************************************************************
 * @brief  Open the reserved store without rebuilding damaged media.
 * @param  ctx Bound module context.
 * @param  report Storage diagnostics for this attempt.
 * @return FUSE_OK or a lock, state, partition or storage error.
 ******************************************************************************/
static fuse_status_t fuse_collections_open_ctx(fuse_collections_ctx_t* ctx, fuse_storage_report_t* report)
{
  fuse_status_t status = fuse_collections_enter(ctx);
  if(status != FUSE_OK) return status;
  const struct fal_partition* part;
  size_t sector;
  if(ctx->store->parent.init_ok) status = FUSE_BUSY;
  else status = fuse_core_resolve(ctx->config->partition, &part, &sector);
  if(status == FUSE_OK && !fuse_collections_fits(ctx->config, part, sector)) status = FUSE_CONFIG;
  if(status == FUSE_OK)
  {
    const uint32_t flags = ctx->config->flags;
    status = fuse_kv_open_locked(ctx->store, part, false, (flags & FUSE_COLLECTIONS_REBUILD_CORRUPT) != 0U, report);
    if(status == FUSE_OK && (flags & (FUSE_COLLECTIONS_CHECK_ON_OPEN | FUSE_COLLECTIONS_REMOVE_INVALID)))
    {
      status = fuse_collections_scan(ctx, false, report);
      if(status == FUSE_INVALID && (flags & FUSE_COLLECTIONS_REMOVE_INVALID)) status = fuse_collections_scan(ctx, true, report);
    }
    if(status != FUSE_OK) fuse_kv_close_locked(ctx->store);
    else FUSE_LOGI("Collections", "Opened %u collections", (unsigned)ctx->config->count);
  }
  fuse_collections_leave(ctx);
  return status;
}

/*******************************************************************************
 * @brief  Close the store under both locks.
 * @param  ctx Bound module context.
 * @return FUSE_OK, FUSE_BUSY or FUSE_NOT_READY.
 ******************************************************************************/
static fuse_status_t fuse_collections_close_ctx(fuse_collections_ctx_t* ctx)
{
  fuse_status_t status = fuse_collections_enter(ctx);
  if(status != FUSE_OK) return status;
  fuse_kv_close_locked(ctx->store);
  fuse_collections_leave(ctx);
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Resolve an item and acquire both locks.
 * @param  ctx Module context.
 * @param  id Collection ID.
 * @param  index Zero-based position.
 * @param  key Receives the full KV key.
 * @param  entry Receives the validated descriptor.
 * @return FUSE_OK with both locks held, otherwise no lock is held.
 ******************************************************************************/
static fuse_status_t fuse_collections_item(const fuse_collections_ctx_t* ctx, fuse_id_t id, uint16_t index, char* key, const fuse_collection_t** entry)
{
  if(!ctx->config) return FUSE_NOT_READY;
  *entry = fuse_collections_find_ctx(ctx, id);
  if(!*entry) return FUSE_UNKNOWN_ID;
  if(index >= (*entry)->capacity) return FUSE_RANGE;
  fuse_collections_key(*entry, index, key);
  return fuse_collections_enter(ctx);
}

/*******************************************************************************
 * @brief  Read one item.
 * @param  ctx Module context.
 * @param  id Collection ID.
 * @param  index Zero-based item position.
 * @param  out Destination.
 * @param  size Exact item size.
 * @return FUSE_ABSENT for an unused index. FUSE_OK or an ID, range, size, argument, state, lock or storage error.
 ******************************************************************************/
static fuse_status_t fuse_collections_get_ctx(const fuse_collections_ctx_t* ctx, fuse_id_t id, uint16_t index, void* out, size_t size)
{
  if(!out) return FUSE_ARGUMENT;
  const fuse_collection_t* entry;
  char key[FDB_KV_NAME_MAX];
  fuse_status_t status = fuse_collections_item(ctx, id, index, key, &entry);
  if(status != FUSE_OK) return status;
  if(size != entry->size) status = FUSE_SIZE;
  else status = fuse_kv_read_locked(ctx->store, key, out, size);
  fuse_collections_leave(ctx);
  return status;
}

/*******************************************************************************
 * @brief  Insert or replace one item at an explicit index.
 * @param  ctx Module context.
 * @param  id Collection ID.
 * @param  index Zero-based item position.
 * @param  value Source bytes.
 * @param  size Exact item size.
 * @return FUSE_OK or an ID, range, size, argument, state, lock or storage error.
 ******************************************************************************/
static fuse_status_t fuse_collections_set_ctx(const fuse_collections_ctx_t* ctx, fuse_id_t id, uint16_t index, const void* value, size_t size)
{
  if(!value) return FUSE_ARGUMENT;
  const fuse_collection_t* entry;
  char key[FDB_KV_NAME_MAX];
  fuse_status_t status = fuse_collections_item(ctx, id, index, key, &entry);
  if(status != FUSE_OK) return status;
  if(size != entry->size) status = FUSE_SIZE;
  else status = fuse_kv_write_locked(ctx->store, key, value, size);
  fuse_collections_leave(ctx);
  return status;
}

/*******************************************************************************
 * @brief  Remove one item without renumbering others.
 * @param  ctx Module context.
 * @param  id Collection ID.
 * @param  index Zero-based item position.
 * @return FUSE_ABSENT for an unused index. FUSE_OK or an ID, range, size, argument, state, lock or storage error.
 ******************************************************************************/
static fuse_status_t fuse_collections_remove_ctx(const fuse_collections_ctx_t* ctx, fuse_id_t id, uint16_t index)
{
  const fuse_collection_t* entry;
  char key[FDB_KV_NAME_MAX];
  fuse_status_t status = fuse_collections_item(ctx, id, index, key, &entry);
  if(status != FUSE_OK) return status;
  status = fuse_kv_remove_locked(ctx->store, key, entry->size);
  fuse_collections_leave(ctx);
  return status;
}

/*******************************************************************************
 * @brief  Write the first vacant item under a single lock.
 * @param  ctx Module context.
 * @param  id Collection ID.
 * @param  value Source bytes.
 * @param  size Exact item size.
 * @param  index Receives the assigned position on success.
 * @return FUSE_FULL if no space remains. FUSE_OK or an ID, range, size, argument, state, lock or storage error.
 ******************************************************************************/
static fuse_status_t fuse_collections_add_ctx(const fuse_collections_ctx_t* ctx, fuse_id_t id, const void* value, size_t size, uint16_t* index)
{
  if(!value || !index) return FUSE_ARGUMENT;
  if(!ctx->config) return FUSE_NOT_READY;
  const fuse_collection_t* entry = fuse_collections_find_ctx(ctx, id);
  if(!entry) return FUSE_UNKNOWN_ID;
  if(size != entry->size) return FUSE_SIZE;
  fuse_status_t status = fuse_collections_enter(ctx);
  if(status != FUSE_OK) return status;

  char key[FDB_KV_NAME_MAX];
  uint16_t i = 0U;
  for(; i < entry->capacity; ++i)
  {
    fuse_collections_key(entry, i, key);
    status = fuse_kv_check_locked(ctx->store, key, size);
    if(status != FUSE_OK) break;
  }
  if(i == entry->capacity) status = FUSE_FULL;
  else if(status == FUSE_ABSENT)
  {
    status = fuse_kv_write_locked(ctx->store, key, value, size);
    if(status == FUSE_OK) *index = i;
  }
  fuse_collections_leave(ctx);
  return status;
}

/*******************************************************************************
 * @brief  Count occupied positions, including records after gaps.
 * @param  ctx Module context.
 * @param  id Collection ID.
 * @param  count Receives the number of occupied items on success.
 * @return FUSE_OK or an argument, ID, state, lock or storage error.
 ******************************************************************************/
static fuse_status_t fuse_collections_get_count_ctx(const fuse_collections_ctx_t* ctx, fuse_id_t id, uint16_t* count)
{
  if(!count) return FUSE_ARGUMENT;
  if(!ctx->config) return FUSE_NOT_READY;
  const fuse_collection_t* entry = fuse_collections_find_ctx(ctx, id);
  if(!entry) return FUSE_UNKNOWN_ID;
  fuse_status_t status = fuse_collections_enter(ctx);
  if(status != FUSE_OK) return status;

  uint16_t used = 0U;
  char key[FDB_KV_NAME_MAX];
  for(uint16_t i = 0U; i < entry->capacity; ++i)
  {
    fuse_collections_key(entry, i, key);
    status = fuse_kv_check_locked(ctx->store, key, entry->size);
    if(status == FUSE_ABSENT) status = FUSE_OK;
    else if(status == FUSE_OK) ++used;
    else break;
  }
  if(status == FUSE_OK) *count = used;
  fuse_collections_leave(ctx);
  return status;
}


/*******************************************************************************
 * @brief  Open with diagnostics, including validation and lock failures.
 * @param  report Optional output for this attempt.
 * @return Final mount status.
 ******************************************************************************/
fuse_status_t fuse_collections_open_report(fuse_storage_report_t* report)
{
  fuse_storage_report_t result = fuse_core_report();
  result.status = fuse_collections_open_ctx(&collections_s, &result);
  if(result.status != FUSE_OK) FUSE_LOGE("Collections", "Open failed, status %d", (int)result.status);
  if(report) *report = result;
  return result.status;
}

/*******************************************************************************
 * Public API
 ******************************************************************************/
fuse_status_t fuse_collections_init(const fuse_collections_config_t* config) { return fuse_collections_init_ctx(&collections_s, config); }
fuse_status_t fuse_collections_open(void) { return fuse_collections_open_report(NULL); }

fuse_status_t fuse_collections_close(void) { return fuse_collections_close_ctx(&collections_s); }
size_t fuse_collections_count(void) { return fuse_collections_count_ctx(&collections_s); }
const fuse_collection_t* fuse_collections_at(size_t index) { return fuse_collections_at_ctx(&collections_s, index); }
const fuse_collection_t* fuse_collections_find(fuse_id_t id) { return fuse_collections_find_ctx(&collections_s, id); }
fuse_status_t fuse_collections_get(fuse_id_t id, uint16_t index, void* out, size_t size) { return fuse_collections_get_ctx(&collections_s, id, index, out, size); }
fuse_status_t fuse_collections_set(fuse_id_t id, uint16_t index, const void* value, size_t size) { return fuse_collections_set_ctx(&collections_s, id, index, value, size); }
fuse_status_t fuse_collections_remove(fuse_id_t id, uint16_t index) { return fuse_collections_remove_ctx(&collections_s, id, index); }
fuse_status_t fuse_collections_add(fuse_id_t id, const void* value, size_t size, uint16_t* index) { return fuse_collections_add_ctx(&collections_s, id, value, size, index); }
fuse_status_t fuse_collections_get_count(fuse_id_t id, uint16_t* count) { return fuse_collections_get_count_ctx(&collections_s, id, count); }

#endif /* FUSE_USE_COLLECTIONS */
