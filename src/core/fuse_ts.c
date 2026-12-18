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

#if FUSE_USE_JOURNALS

#include "fuse_ts_internal.h"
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
/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Supply the required FlashDB clock callback for explicit-index writes.
 * @param  None.
 * @return Zero. Only fdb_tsl_append_with_ts assigns indices.
 ******************************************************************************/
static fdb_time_t fuse_ts_clock(void)
{
  return 0;
}

/*******************************************************************************
 * @brief  Translate FlashDB errors, giving device failures priority.
 * @param  db Selected TSDB handle under the storage lock.
 * @param  result FlashDB operation result.
 * @return FUSE_OK, FUSE_FULL, FUSE_IO or FUSE_INVALID.
 ******************************************************************************/
static fuse_status_t fuse_ts_result(fuse_ts_ctx_t* db, fdb_err_t result)
{
  if(db->parent.fuse_io_error) return FUSE_IO;
  if(result == FDB_SAVED_FULL) return FUSE_FULL;
  if(result != FDB_NO_ERR) return FUSE_INVALID;
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Skip interrupted slots and capture the first committed entry.
 * @param  record Candidate TSDB entry.
 * @param  arg Destination record descriptor.
 * @return True to stop the iterator after copying a record.
 ******************************************************************************/
static bool fuse_ts_capture(fdb_tsl_t record, void* arg)
{
  if(record->status != FDB_TSL_WRITE) return false;
  *(struct fdb_tsl*)arg = *record;
  return true;
}

/*******************************************************************************
 * @brief  Deinitialize the selected database and reset transient errors.
 * @param  db Selected TSDB handle under the storage lock.
 * @return None.
 ******************************************************************************/
void fuse_ts_close_locked(fuse_ts_ctx_t* db)
{
  if(db->parent.init_ok) (void)fdb_tsdb_deinit(db);
  memset(db, 0, sizeof *db);
}

/*******************************************************************************
 * @brief  Mount an existing journal or format a verified empty partition.
 * @param  db Selected journal.
 * @param  name Persistent partition name.
 * @param  size Maximum record length.
 * @param  create Allow initial formatting.
 * @return FUSE_OK, FUSE_INVALID or FUSE_IO.
 ******************************************************************************/
static fuse_status_t fuse_ts_mount(fuse_ts_ctx_t* db, const char* name, size_t size, bool create)
{
  fuse_ts_close_locked(db);
  db->parent.not_formatable = !create;
  fdb_err_t result = fdb_tsdb_init(db, name, name, fuse_ts_clock, size, NULL);
  return fuse_ts_result(db, result);
}

/*******************************************************************************
 * @brief  Mount a journal or initialize verified blank media.
 * @param  db Selected TSDB handle under the storage lock.
 * @param  partition TS partition ID.
 * @param  size Maximum payload in bytes.
 * @param  rollover True to recycle the oldest sector when full.
 * @param  rebuild Permit replacement of a damaged journal.
 * @param  report Mount diagnostics.
 * @return FUSE_OK, FUSE_BUSY, FUSE_CONFIG, FUSE_SIZE, FUSE_INVALID or FUSE_IO.
 ******************************************************************************/
fuse_status_t fuse_ts_open_locked(fuse_ts_ctx_t* db, fuse_partition_t partition, size_t size, bool rollover, bool rebuild, fuse_storage_report_t* report)
{
  if(db->parent.init_ok) return FUSE_BUSY;
  const struct fal_partition* part;
  size_t sector;
  fuse_status_t status = fuse_core_resolve(partition, &part, &sector);
  if(status != FUSE_OK) return status;
  if(size > fdb_tsl_max_payload(sector)) return FUSE_SIZE;

  status = fuse_ts_mount(db, part->name, size, false);
  if(status == FUSE_INVALID)
  {
    FUSE_LOGW("TS", "Mount failed for '%s', retrying", part->name);
    status = fuse_ts_mount(db, part->name, size, false);
    if(status == FUSE_OK) report->recovered = true;
  }
  if(status == FUSE_INVALID)
  {
    fuse_ts_close_locked(db);
    status = fuse_core_prepare_format(part, fdb_ts_empty_header, rebuild, report);
    if(status == FUSE_NEEDS_RECOVERY) return FUSE_INVALID;
    if(status != FUSE_OK) return status;
    status = fuse_ts_mount(db, part->name, size, true);
    if(status == FUSE_OK) status = fuse_ts_mount(db, part->name, size, false);
    report->created = status == FUSE_OK;
    if(report->created) FUSE_LOGI("TS", "Created '%s'", part->name);
  }
  if(status == FUSE_OK && db->parent.fuse_needs_recovery)
  {
    report->recovered = true;
    report->repaired = 1U;
    FUSE_LOGW("TS", "Recovered interrupted rollover in '%s'", part->name);
  }
  if(status == FUSE_OK) fdb_tsdb_control(db, FDB_TSDB_CTRL_SET_ROLLOVER, &rollover);
  else fuse_ts_close_locked(db);
  return status;
}

/*******************************************************************************
 * @brief  Commit the next index together with its payload.
 * @param  db Selected TSDB handle under the storage lock.
 * @param  data Source buffer.
 * @param  size Validated record length in bytes.
 * @param  index Optional committed index.
 * @return FUSE_OK, FUSE_FULL, FUSE_IO or FUSE_INVALID.
 ******************************************************************************/
fuse_status_t fuse_ts_append_locked(fuse_ts_ctx_t* db, const void* data, size_t size, uint64_t* index)
{
  if(db->last_time == INT64_MAX) return FUSE_FULL;
  const fdb_time_t next = db->last_time + 1;
  struct fdb_blob blob =
  {
    .buf   = (void*)data,
    .size  = size,
    .saved = { .meta_addr = 0U, .addr = 0U, .len = 0U }
  };
  fuse_status_t status = fuse_ts_result(db, fdb_tsl_append_with_ts(db, &blob, next));
  if(status == FUSE_OK && index) *index = (uint64_t)next;
  return status;
}

/*******************************************************************************
 * @brief  Locate the oldest committed record.
 * @param  db Selected TSDB handle under the storage lock.
 * @param  first Receives the first retained index or zero when empty.
 * @return FUSE_OK, FUSE_IO or FUSE_INVALID.
 ******************************************************************************/
fuse_status_t fuse_ts_first_locked(fuse_ts_ctx_t* db, uint64_t* first)
{
  struct fdb_tsl record =
  {
    .status  = FDB_TSL_UNUSED,
    .time    = 0,
    .log_len = 0U,
    .addr    = { .index = 0U, .log = 0U }
  };
  fdb_tsl_iter(db, fuse_ts_capture, &record);
  if(db->parent.fuse_io_error) return FUSE_IO;
  if(record.status != FDB_TSL_WRITE)
  {
    *first = 0U;
    return db->last_time == 0 ? FUSE_OK : FUSE_INVALID;
  }
  if(record.time <= 0 || record.time > db->last_time) return FUSE_INVALID;
  *first = (uint64_t)record.time;
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Read a single indexed payload without truncation.
 * @param  db Selected TSDB handle under the storage lock.
 * @param  index Absolute record index starting at one.
 * @param  out Destination buffer.
 * @param  capacity Available bytes.
 * @param  size Optional actual or required byte count.
 * @return FUSE_OK, FUSE_RANGE, FUSE_ABSENT, FUSE_INVALID, FUSE_SIZE or FUSE_IO.
 ******************************************************************************/
fuse_status_t fuse_ts_read_locked(fuse_ts_ctx_t* db, uint64_t index, void* out, size_t capacity, size_t* size)
{
  if(!index || index > INT64_MAX) return FUSE_RANGE;
  if(index > (uint64_t)db->last_time) return FUSE_ABSENT;
  struct fdb_tsl record =
  {
    .status  = FDB_TSL_UNUSED,
    .time    = 0,
    .log_len = 0U,
    .addr    = { .index = 0U, .log = 0U }
  };
  fdb_tsl_iter_by_time(db, (fdb_time_t)index, (fdb_time_t)index, fuse_ts_capture, &record);
  if(db->parent.fuse_io_error) return FUSE_IO;
  if(record.status != FDB_TSL_WRITE) return FUSE_ABSENT;
  if(!record.log_len || record.log_len > db->max_len) return FUSE_INVALID;
  if(record.addr.log < record.addr.index || record.addr.log >= db->parent.max_size) return FUSE_INVALID;
  if(record.addr.log / db->parent.sec_size != record.addr.index / db->parent.sec_size) return FUSE_INVALID;
  if(record.log_len > db->parent.sec_size - record.addr.log % db->parent.sec_size) return FUSE_INVALID;
  if(size) *size = record.log_len;
  if(capacity < record.log_len) return FUSE_SIZE;

  struct fdb_blob blob =
  {
    .buf   = out,
    .size  = capacity,
    .saved = { .meta_addr = 0U, .addr = 0U, .len = 0U }
  };
  fdb_tsl_to_blob(&record, &blob);
  return fdb_blob_read(&db->parent, &blob) == record.log_len ? FUSE_OK : FUSE_IO;
}

/*******************************************************************************
 * @brief  Erase all sectors in the selected database.
 * @param  db Selected TSDB handle under the storage lock.
 * @return FUSE_OK or FUSE_IO.
 ******************************************************************************/
fuse_status_t fuse_ts_clear_locked(fuse_ts_ctx_t* db)
{
  fdb_tsl_clean(db);
  return fuse_ts_result(db, FDB_NO_ERR);
}

#endif /* FUSE_USE_JOURNALS */
