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
#if FUSE_KV_MAX_VALUE
#include "fuse_kv_internal.h"
#include <string.h>

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
typedef enum
{
  FUSE_MOUNT_READ_ONLY,
  FUSE_MOUNT_EXISTING,
  FUSE_MOUNT_CREATE
} fuse_mount_mode_t;

/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
static fuse_kv_ctx_t fuse_kv_ctx_s[FUSE_KV_PART_COUNT];
static bool fuse_kv_reserved_s[FUSE_KV_PART_COUNT];
static uint8_t fuse_kv_readback_s[FUSE_KV_MAX_VALUE];

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Reserve a closed partition before concurrent access begins.
 * @param  stores Compact KV context pool.
 * @param  reserved Reservation flags indexed by pool position.
 * @param  id Requested partition.
 * @param  store Persistent module handle, initially NULL.
 * @return FUSE_OK, FUSE_CONFIG or FUSE_BUSY. Failure keeps the previous reservation.
 ******************************************************************************/
static fuse_status_t fuse_kv_bind_ctx(fuse_kv_ctx_t* stores, bool* reserved, fuse_partition_t id, fuse_kv_ctx_t** store)
{
  const size_t index = fuse_core_slot(id, FUSE_KV);
  if(index >= FUSE_KV_PART_COUNT || !store) return FUSE_CONFIG;
  fuse_kv_ctx_t* slot = &stores[index];
  if(slot->parent.init_ok || (*store && (*store)->parent.init_ok)) return FUSE_BUSY;
  if(*store == slot) return FUSE_OK;
  if(reserved[index]) return FUSE_BUSY;

  if(*store)
  {
    for(size_t i = 0; i < FUSE_KV_PART_COUNT; ++i)
    {
      if(&stores[i] == *store) reserved[i] = false;
    }
  }
  reserved[index] = true;
  *store = slot;
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Account for one complete record without splitting it across sectors.
 * @param  budget Current sector space and number of sectors used.
 * @param  key Validated key.
 * @param  size Stored value length.
 * @return False if the record cannot fit in a single sector.
 ******************************************************************************/
bool fuse_kv_budget_record(fuse_kv_budget_t* budget, const char* key, size_t size)
{
  const size_t bytes = fuse_kv_record_size(key, size);
  if(bytes > budget->capacity) return false;
  if(bytes > budget->remaining)
  {
    ++budget->used;
    budget->remaining = budget->capacity;
  }
  budget->remaining -= bytes;
  return true;
}

/*******************************************************************************
 * Mount and media inspection
 ******************************************************************************/
/*******************************************************************************
 * @brief  Mount the KV partition with explicit write and format policies.
 * @param  ctx Selected partition handle.
 * @param  name Validated FAL partition name.
 * @param  mode Inspection, normal recovery or creation on verified blank media.
 * @return FUSE_OK, FUSE_IO, FUSE_FULL, FUSE_INVALID, FUSE_NEEDS_RECOVERY or FUSE_CONFIG.
 ******************************************************************************/
static fuse_status_t fuse_kv_mount(fuse_kv_ctx_t* ctx, const char* name, fuse_mount_mode_t mode)
{
  fuse_kv_close_locked(ctx);
  bool no_format = mode != FUSE_MOUNT_CREATE;
  ctx->parent.fuse_read_only = mode == FUSE_MOUNT_READ_ONLY;
  fdb_kvdb_control(ctx, FDB_KVDB_CTRL_SET_NOT_FORMAT, &no_format);
  fdb_err_t err = fdb_kvdb_init(ctx, name, name, NULL, NULL);
  if(ctx->parent.fuse_io_error) return FUSE_IO;
  if(ctx->parent.fuse_needs_recovery) return FUSE_NEEDS_RECOVERY;
  if(err == FDB_NO_ERR) return FUSE_OK;
  if(err == FDB_SAVED_FULL) return FUSE_FULL;
  return err == FDB_READ_ERR ? FUSE_INVALID : FUSE_CONFIG;
}

/*******************************************************************************
 * KV operations under the storage lock
 ******************************************************************************/
/*******************************************************************************
 * @brief  Calculate the FlashDB record size with word-aligned key and value.
 * @param  key Validated FlashDB key.
 * @param  size Value length in bytes.
 * @return Number of bytes occupied by a record including its header.
 ******************************************************************************/
size_t fuse_kv_record_size(const char* key, size_t size)
{
  const size_t key_bytes = (strlen(key) + 3U) & ~(size_t)3U;
  const size_t value_bytes = (size + 3U) & ~(size_t)3U;
  return FUSE_KV_HEADER_SIZE + key_bytes + value_bytes;
}

/*******************************************************************************
 * @brief  Check the FlashDB key length including space for its terminator.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @return True if the key can be stored.
 ******************************************************************************/
bool fuse_kv_key_valid(const char* key)
{
  return key && key[0] && strlen(key) < FDB_KV_NAME_MAX;
}

/*******************************************************************************
 * @brief  Release the KV handle and discard per-mount errors.
 * @param  ctx Selected partition handle.
 * @return None.
 ******************************************************************************/
void fuse_kv_close_locked(fuse_kv_ctx_t* ctx)
{
  if(!ctx) return;
  if(ctx->parent.init_ok) (void)fdb_kvdb_deinit(ctx);
  memset(ctx, 0, sizeof *ctx);
}

/*******************************************************************************
 * @brief  Mount a validated partition under the shared lock.
 * @param  ctx Selected partition handle.
 * @param  part Validated FAL entry.
 * @param  probe Forbid writes during inspection.
 * @param  rebuild Allow erasing a structurally damaged database.
 * @param  result Receives creation and rebuild flags.
 * @return FUSE_OK or the first storage error.
 ******************************************************************************/
fuse_status_t fuse_kv_open_locked(fuse_kv_ctx_t* ctx, const struct fal_partition* part, bool probe, bool rebuild, fuse_storage_report_t* result)
{
  if(ctx->parent.init_ok) return FUSE_BUSY;
  *result = fuse_core_report();
  FUSE_LOGD("KV", "Opening '%s'%s", part->name, probe ? " read-only" : "");
  const fuse_mount_mode_t mode = probe ? FUSE_MOUNT_READ_ONLY : FUSE_MOUNT_EXISTING;
  fuse_status_t status = fuse_kv_mount(ctx, part->name, mode);
  if(status != FUSE_INVALID) return status;
  FUSE_LOGW("KV", "Mount failed for '%s', retrying", part->name);
  status = fuse_kv_mount(ctx, part->name, mode);
  if(status == FUSE_OK) result->recovered = true;
  if(status != FUSE_INVALID) return status;
  if(probe) return fuse_core_scan(part);

  if(fdb_kv_resume_gc(ctx))
  {
    status = fuse_kv_mount(ctx, part->name, FUSE_MOUNT_EXISTING);
    if(status == FUSE_OK)
    {
      result->recovered = true;
      result->repaired = 1U;
      FUSE_LOGW("KV", "Repaired empty sector in '%s'", part->name);
    }
    return status;
  }
  if(ctx->parent.fuse_io_error) return FUSE_IO;

  status = fuse_core_prepare_format(part, fdb_kv_empty_header, rebuild, result);
  if(status != FUSE_OK) return status;
  status = fuse_kv_mount(ctx, part->name, FUSE_MOUNT_CREATE);
  if(status != FUSE_OK) return status;
  status = fuse_kv_mount(ctx, part->name, FUSE_MOUNT_EXISTING);
  result->created = status == FUSE_OK;
  if(result->created) FUSE_LOGI("KV", "Created '%s'", part->name);
  return status;
}

/*******************************************************************************
 * @brief  Resolve a committed value without copying its payload.
 * @param  ctx Selected KV handle under the storage lock.
 * @param  key Nonempty FlashDB key.
 * @param  blob Optional destination for the location and length.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_NOT_READY, FUSE_ABSENT, FUSE_IO or FUSE_NEEDS_RECOVERY.
 ******************************************************************************/
static fuse_status_t fuse_kv_lookup_locked(fuse_kv_ctx_t* ctx, const char* key, struct fdb_blob* blob)
{
  if(!ctx || !fuse_kv_key_valid(key)) return FUSE_ARGUMENT;
  if(!ctx->parent.init_ok) return FUSE_NOT_READY;
  struct fdb_kv kv =
  {
    .status = FDB_KV_UNUSED,
    .crc_is_ok = false,
    .name_len = 0U,
    .magic = 0U,
    .len = 0U,
    .value_len = 0U,
    .name = {0},
    .addr = { .start = 0U, .value = 0U }
  };
  if(ctx->parent.fuse_io_error) return FUSE_IO;
  fdb_kv_t found = fdb_kv_get_obj(ctx, key, &kv);
  if(ctx->parent.fuse_io_error) return FUSE_IO;
  if(ctx->parent.fuse_needs_recovery) return FUSE_NEEDS_RECOVERY;
  if(!found) return FUSE_ABSENT;
  if(blob) fdb_kv_to_blob(&kv, blob);
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Read one exact-length value while retaining lower-level errors.
 * @param  ctx Selected partition handle.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @param  out Destination with at least size bytes.
 * @param  size Exact byte count.
 * @return FUSE_OK, FUSE_ABSENT, FUSE_INVALID, FUSE_IO or FUSE_NEEDS_RECOVERY.
 ******************************************************************************/
fuse_status_t fuse_kv_read_locked(fuse_kv_ctx_t* ctx, const char* key, void* out, size_t size)
{
  if(!out || !size) return FUSE_ARGUMENT;
  struct fdb_blob blob =
  {
    .buf = out,
    .size = size,
    .saved = { .meta_addr = 0U, .addr = 0U, .len = 0U }
  };
  fuse_status_t status = fuse_kv_lookup_locked(ctx, key, &blob);
  if(status != FUSE_OK) return status;
  if(blob.saved.len != size) return FUSE_INVALID;
  size_t bytes_read = fdb_blob_read(&ctx->parent, &blob);
  if(bytes_read != size || ctx->parent.fuse_io_error) return FUSE_IO;
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Skip identical bytes and verify each replacement by reading it back.
 * @param  readback Shared verification buffer protected by the core lock.
 * @param  ctx Selected partition handle.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @param  value Source bytes.
 * @param  size Exact byte count.
 * @return FUSE_OK on verified success, otherwise a size, storage or verification error.
 ******************************************************************************/
static fuse_status_t fuse_kv_write_verified(uint8_t* readback, fuse_kv_ctx_t* ctx, const char* key, const void* value, size_t size)
{
  if(!ctx || !fuse_kv_key_valid(key) || !value || !size) return FUSE_ARGUMENT;
  if(!ctx->parent.init_ok) return FUSE_NOT_READY;
  if(ctx->parent.fuse_read_only) return FUSE_ACCESS;
  if(size > FUSE_KV_MAX_VALUE) return FUSE_SIZE;
  if(fuse_kv_record_size(key, size) > ctx->parent.sec_size - FUSE_KV_RESERVE) return FUSE_SIZE;
  fuse_status_t status = fuse_kv_read_locked(ctx, key, readback, size);
  if(status == FUSE_OK && !memcmp(readback, value, size)) return FUSE_OK;
  if(status != FUSE_OK && status != FUSE_ABSENT && status != FUSE_INVALID)
  {
    FUSE_LOGE("KV", "Read before write failed for '%s', status %d", key, (int)status);
    return status;
  }
  struct fdb_blob blob =
  {
    .buf = NULL,
    .size = 0U,
    .saved = { .meta_addr = 0U, .addr = 0U, .len = 0U }
  };
  fdb_err_t err = fdb_kv_set_blob(ctx, key, fdb_blob_make(&blob, value, size));
  if(ctx->parent.fuse_io_error) status = FUSE_IO;
  else if(err == FDB_SAVED_FULL) status = FUSE_FULL;
  else if(err != FDB_NO_ERR) status = FUSE_VERIFY;
  else
  {
    status = fuse_kv_read_locked(ctx, key, readback, size);
    if(status != FUSE_IO && (status != FUSE_OK || memcmp(readback, value, size))) status = FUSE_VERIFY;
  }
  if(status != FUSE_OK) FUSE_LOGE("KV", "Write failed for '%s', status %d", key, (int)status);
  else FUSE_LOGD("KV", "Verified '%s', %u bytes", key, (unsigned)size);
  return status;
}

/*******************************************************************************
 * @brief  Delete a previously checked key from a writable database.
 * @param  ctx Open KV handle under the storage lock.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @return FUSE_OK, FUSE_VERIFY, FUSE_IO or FUSE_NEEDS_RECOVERY.
 ******************************************************************************/
fuse_status_t fuse_kv_delete_locked(fuse_kv_ctx_t* ctx, const char* key)
{
  fdb_err_t result = fdb_kv_del(ctx, key);
  if(ctx->parent.fuse_io_error) return FUSE_IO;
  if(ctx->parent.fuse_needs_recovery) return FUSE_NEEDS_RECOVERY;
  if(result != FDB_NO_ERR) return FUSE_VERIFY;

  fuse_status_t status = fuse_kv_lookup_locked(ctx, key, NULL);
  if(status == FUSE_ABSENT) return FUSE_OK;
  return status == FUSE_OK ? FUSE_VERIFY : status;
}

/*******************************************************************************
 * @brief  Check the stored size and content before deleting a record.
 * @param  ctx Open module partition.
 * @param  key Validated record key.
 * @param  size Expected value length.
 * @return FUSE_OK after verified removal, FUSE_ABSENT or a storage error.
 ******************************************************************************/
fuse_status_t fuse_kv_remove_locked(fuse_kv_ctx_t* ctx, const char* key, size_t size)
{
  fuse_status_t status = fuse_kv_check_locked(ctx, key, size);
  if(status != FUSE_OK) return status;
  if(ctx->parent.fuse_read_only) return FUSE_ACCESS;

  return fuse_kv_delete_locked(ctx, key);
}

/*******************************************************************************
 * Application access to unreserved partitions
 ******************************************************************************/
/*******************************************************************************
 * @brief  Select a user partition and acquire the common lock.
 * @param  id Configured partition identifier.
 * @param  out Receives the selected handle on success.
 * @return FUSE_OK when locked, otherwise an argument, ownership or lock error.
 ******************************************************************************/
static fuse_status_t fuse_kv_enter(fuse_partition_t id, fuse_kv_ctx_t** out)
{
  if((unsigned)id >= FUSE_PART_COUNT) return FUSE_ARGUMENT;
  const size_t slot = fuse_core_slot(id, FUSE_KV);
  if(slot >= FUSE_KV_PART_COUNT || fuse_kv_reserved_s[slot]) return FUSE_ACCESS;
  *out = &fuse_kv_ctx_s[slot];
  return fuse_core_enter() ? FUSE_OK : FUSE_BUSY;
}

/*******************************************************************************
 * @brief  Open a user partition without destructive recovery.
 * @param  id Configured partition identifier.
 * @param  probe True for a read-only mount.
 * @param  result Mount diagnostics.
 * @return FUSE_OK or a validation, access or mount error.
 ******************************************************************************/
static fuse_status_t fuse_kv_open_ctx(fuse_partition_t id, bool probe, fuse_storage_report_t* result)
{
  fuse_kv_ctx_t* ctx;
  fuse_status_t status = fuse_kv_enter(id, &ctx);
  if(status != FUSE_OK) return status;
  const struct fal_partition* part;
  size_t sector;
  status = fuse_core_resolve(id, &part, &sector);
  if(status == FUSE_OK && ctx->parent.init_ok) status = FUSE_BUSY;
  if(status == FUSE_OK)
  {
    status = fuse_kv_open_locked(ctx, part, probe, false, result);
    if(status != FUSE_OK) fuse_kv_close_locked(ctx);
  }
  fuse_core_leave();
  return status;
}

/*******************************************************************************
 * @brief  Read one exact-length value from an open user KVDB.
 * @param  id Partition ID from fuse_partition_t.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @param  out Destination buffer.
 * @param  size Expected byte count.
 * @return FUSE_OK, FUSE_ABSENT, FUSE_INVALID for a size mismatch or an error.
 ******************************************************************************/
static fuse_status_t fuse_kv_read_ctx(fuse_partition_t id, const char* key, void* out, size_t size)
{
  fuse_kv_ctx_t* ctx;
  fuse_status_t status = fuse_kv_enter(id, &ctx);
  if(status != FUSE_OK) return status;
  status = fuse_kv_read_locked(ctx, key, out, size);
  fuse_core_leave();
  return status;
}

/*******************************************************************************
 * @brief  Write a value and verify its contents. Skip identical data.
 * @param  id Partition ID from fuse_partition_t.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @param  value Source buffer.
 * @param  size Byte count up to FUSE_KV_MAX_VALUE.
 * @return FUSE_OK on success, FUSE_ACCESS for read-only or reserved partitions, or an error.
 ******************************************************************************/
static fuse_status_t fuse_kv_write_ctx(fuse_partition_t id, const char* key, const void* value, size_t size)
{
  fuse_kv_ctx_t* ctx;
  fuse_status_t status = fuse_kv_enter(id, &ctx);
  if(status != FUSE_OK) return status;
  status = fuse_kv_write_locked(ctx, key, value, size);
  fuse_core_leave();
  return status;
}

/*******************************************************************************
 * @brief  Read the stored value length without copying the payload.
 * @param  id User KV partition ID.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @param  size Receives the byte count on success.
 * @return FUSE_OK, FUSE_ABSENT, FUSE_ARGUMENT or an access or storage error.
 ******************************************************************************/
static fuse_status_t fuse_kv_size_ctx(fuse_partition_t id, const char* key, size_t* size)
{
  if(!size) return FUSE_ARGUMENT;
  fuse_kv_ctx_t* ctx;
  fuse_status_t status = fuse_kv_enter(id, &ctx);
  if(status != FUSE_OK) return status;
  struct fdb_blob blob =
  {
    .buf = NULL,
    .size = 0U,
    .saved = { .meta_addr = 0U, .addr = 0U, .len = 0U }
  };
  status = fuse_kv_lookup_locked(ctx, key, &blob);
  if(status == FUSE_OK) *size = blob.saved.len;
  fuse_core_leave();
  return status;
}

/*******************************************************************************
 * @brief  Check whether a committed key exists.
 * @param  id User KV partition ID.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @param  exists Receives true for a present key or false for a missing key.
 * @return FUSE_OK for both presence and absence, otherwise an argument, access or storage error.
 ******************************************************************************/
static fuse_status_t fuse_kv_exists_ctx(fuse_partition_t id, const char* key, bool* exists)
{
  if(!exists) return FUSE_ARGUMENT;
  size_t size;
  fuse_status_t status = fuse_kv_size_ctx(id, key, &size);
  if(status != FUSE_OK && status != FUSE_ABSENT) return status;
  *exists = status == FUSE_OK;
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Delete one key and verify its absence under the same lock.
 * @param  id User KV partition ID.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @return FUSE_OK, FUSE_ABSENT, FUSE_ACCESS, FUSE_VERIFY or an argument or storage error.
 ******************************************************************************/
static fuse_status_t fuse_kv_remove_ctx(fuse_partition_t id, const char* key)
{
  fuse_kv_ctx_t* ctx;
  fuse_status_t status = fuse_kv_enter(id, &ctx);
  if(status != FUSE_OK) return status;
  if(ctx->parent.fuse_read_only) status = FUSE_ACCESS;
  else status = fuse_kv_lookup_locked(ctx, key, NULL);
  if(status == FUSE_OK) status = fuse_kv_delete_locked(ctx, key);
  fuse_core_leave();
  return status;
}

/*******************************************************************************
 * @brief  Erase all keys in one writable user KV partition and reopen it.
 * @param  id User KV partition ID.
 * @return FUSE_OK, FUSE_NOT_READY, FUSE_ACCESS or a storage error. A failed erase closes the handle.
 ******************************************************************************/
static fuse_status_t fuse_kv_clear_ctx(fuse_partition_t id)
{
  fuse_kv_ctx_t* ctx;
  fuse_status_t status = fuse_kv_enter(id, &ctx);
  if(status != FUSE_OK) return status;
  if(!ctx->parent.init_ok) status = FUSE_NOT_READY;
  else if(ctx->parent.fuse_read_only) status = FUSE_ACCESS;
  else if(ctx->parent.fuse_io_error) status = FUSE_IO;
  else
  {
    const char* name = ctx->parent.name;
    fdb_err_t result = fdb_kv_set_default(ctx);
    if(ctx->parent.fuse_io_error) status = FUSE_IO;
    else if(result != FDB_NO_ERR) status = FUSE_VERIFY;
    else status = fuse_kv_mount(ctx, name, FUSE_MOUNT_EXISTING);
    if(status != FUSE_OK) fuse_kv_close_locked(ctx);
  }
  fuse_core_leave();
  return status;
}

/*******************************************************************************
 * @brief  Release only the selected user KVDB.
 * @param  id Partition ID from fuse_partition_t.
 * @return FUSE_OK on success, FUSE_NOT_READY if closed or an access error.
 ******************************************************************************/
static fuse_status_t fuse_kv_close_ctx(fuse_partition_t id)
{
  fuse_kv_ctx_t* ctx;
  fuse_status_t status = fuse_kv_enter(id, &ctx);
  if(status != FUSE_OK) return status;
  if(ctx->parent.init_ok) fuse_kv_close_locked(ctx);
  else status = FUSE_NOT_READY;
  fuse_core_leave();
  return status;
}

/*******************************************************************************
 * @brief  Collect diagnostics even if acquiring the lock fails.
 * @param  id User partition ID.
 * @param  probe Read-only access.
 * @param  report Optional diagnostics.
 * @return Final mount status.
 ******************************************************************************/
static fuse_status_t fuse_kv_start(fuse_partition_t id, bool probe, fuse_storage_report_t* report)
{
  fuse_storage_report_t result = fuse_core_report();
  result.status = fuse_kv_open_ctx(id, probe, &result);
  if(result.status == FUSE_OK) FUSE_LOGI("KV", "Opened partition %u", (unsigned)id);
  else if(result.status != FUSE_EMPTY) FUSE_LOGE("KV", "Open failed for partition %u, status %d", (unsigned)id, (int)result.status);
  if(report) *report = result;
  return result.status;
}

/*******************************************************************************
 * Context wrappers
 ******************************************************************************/
fuse_status_t fuse_kv_bind(fuse_partition_t id, fuse_kv_ctx_t** store) { return fuse_kv_bind_ctx(fuse_kv_ctx_s, fuse_kv_reserved_s, id, store); }
fuse_status_t fuse_kv_check_locked(fuse_kv_ctx_t* ctx, const char* key, size_t size) { return size > sizeof fuse_kv_readback_s ? FUSE_SIZE : fuse_kv_read_locked(ctx, key, fuse_kv_readback_s, size); }
fuse_status_t fuse_kv_write_locked(fuse_kv_ctx_t* ctx, const char* key, const void* value, size_t size) { return fuse_kv_write_verified(fuse_kv_readback_s, ctx, key, value, size); }
fuse_status_t fuse_kv_open(fuse_partition_t id) { return fuse_kv_start(id, false, NULL); }
fuse_status_t fuse_kv_open_report(fuse_partition_t id, fuse_storage_report_t* report) { return fuse_kv_start(id, false, report); }
fuse_status_t fuse_kv_open_safe(fuse_partition_t id) { return fuse_kv_start(id, true, NULL); }
fuse_status_t fuse_kv_read(fuse_partition_t id, const char* key, void* out, size_t size) { return fuse_kv_read_ctx(id, key, out, size); }
fuse_status_t fuse_kv_write(fuse_partition_t id, const char* key, const void* value, size_t size) { return fuse_kv_write_ctx(id, key, value, size); }
fuse_status_t fuse_kv_size(fuse_partition_t id, const char* key, size_t* size) { return fuse_kv_size_ctx(id, key, size); }
fuse_status_t fuse_kv_exists(fuse_partition_t id, const char* key, bool* exists) { return fuse_kv_exists_ctx(id, key, exists); }
fuse_status_t fuse_kv_remove(fuse_partition_t id, const char* key) { return fuse_kv_remove_ctx(id, key); }
fuse_status_t fuse_kv_clear(fuse_partition_t id) { return fuse_kv_clear_ctx(id); }
fuse_status_t fuse_kv_close(fuse_partition_t id) { return fuse_kv_close_ctx(id); }

#endif /* FUSE_KV_MAX_VALUE */
