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

#include "fuse_journals.h"
#include "fuse_ts_internal.h"
#include <string.h>

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
typedef struct
{
  const fuse_journals_config_t* config;
  fuse_ts_ctx_t* stores;
  const fuse_journals_reader_t* owner[FUSE_TS_PART_COUNT];
  uint32_t generation[FUSE_TS_PART_COUNT];
} fuse_journals_ctx_t;

/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
static fuse_ts_ctx_t stores_s[FUSE_TS_PART_COUNT];
static fuse_journals_ctx_t journals_s =
{
  .config = NULL,
  .stores = stores_s,
  .owner = {NULL},
  .generation = {0U}
};

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Bind the immutable journal table before starting tasks.
 * @param  ctx Journals module context.
 * @param  config Static configuration with one unique partition per journal.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_CONFIG or FUSE_BUSY.
 ******************************************************************************/
static fuse_status_t fuse_journals_init_ctx(fuse_journals_ctx_t* ctx, const fuse_journals_config_t* config)
{
  if(!config) return FUSE_ARGUMENT;
  if(!config->table || !config->count || config->count > FUSE_TS_PART_COUNT) return FUSE_CONFIG;
  if((config->lock == NULL) != (config->unlock == NULL)) return FUSE_CONFIG;
  for(size_t i = 0; i < FUSE_TS_PART_COUNT; ++i)
  {
    if(ctx->stores[i].parent.init_ok) return FUSE_BUSY;
  }
  for(size_t i = 0; i < config->count; ++i)
  {
    const fuse_journal_t* entry = &config->table[i];
    if(fuse_core_slot(entry->partition, FUSE_TS) >= FUSE_TS_PART_COUNT) return FUSE_CONFIG;
    if(!entry->size || (entry->flags & ~(FUSE_JOURNALS_ROLLOVER | FUSE_JOURNALS_VARIABLE | FUSE_JOURNALS_CHECK_ON_OPEN | FUSE_JOURNALS_REBUILD_CORRUPT))) return FUSE_CONFIG;
    for(size_t j = 0; j < i; ++j)
    {
      const fuse_journal_t* previous = &config->table[j];
      if(entry->id == previous->id || entry->partition == previous->partition) return FUSE_CONFIG;
    }
  }
  ctx->config = config;
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Count configured journals.
 * @param  ctx Journals module context.
 * @return Table length or zero before initialization.
 ******************************************************************************/
static size_t fuse_journals_count_ctx(const fuse_journals_ctx_t* ctx)
{
  return ctx->config ? ctx->config->count : 0U;
}

/*******************************************************************************
 * @brief  Look up a journal by table position.
 * @param  ctx Journals module context.
 * @param  index Zero-based table position.
 * @return Descriptor or NULL outside the table.
 ******************************************************************************/
static const fuse_journal_t* fuse_journals_at_ctx(const fuse_journals_ctx_t* ctx, size_t index)
{
  return index < fuse_journals_count_ctx(ctx) ? &ctx->config->table[index] : NULL;
}

/*******************************************************************************
 * @brief  Look up a journal by application ID.
 * @param  ctx Journals module context.
 * @param  id Application journal ID.
 * @return Descriptor or NULL before initialization or for an unknown ID.
 ******************************************************************************/
static const fuse_journal_t* fuse_journals_find_ctx(const fuse_journals_ctx_t* ctx, fuse_id_t id)
{
  if(!ctx->config) return NULL;
  for(size_t i = 0; i < ctx->config->count; ++i)
  {
    if(ctx->config->table[i].id == id) return &ctx->config->table[i];
  }
  return NULL;
}

/*******************************************************************************
 * @brief  Resolve the ID and acquire the module lock before the storage lock.
 * @param  ctx Journals module context.
 * @param  id Application journal ID.
 * @param  entry Receives the immutable descriptor.
 * @param  db Receives the corresponding storage handle.
 * @return FUSE_OK, FUSE_NOT_READY, FUSE_UNKNOWN_ID or FUSE_BUSY.
 ******************************************************************************/
static fuse_status_t fuse_journals_enter(fuse_journals_ctx_t* ctx, fuse_id_t id, const fuse_journal_t** entry, fuse_ts_ctx_t** db)
{
  if(!ctx->config) return FUSE_NOT_READY;
  *entry = fuse_journals_find_ctx(ctx, id);
  if(!*entry) return FUSE_UNKNOWN_ID;
  if(ctx->config->lock && !ctx->config->lock()) return FUSE_BUSY;
  if(!fuse_core_enter())
  {
    if(ctx->config->unlock) ctx->config->unlock();
    return FUSE_BUSY;
  }
  *db = &ctx->stores[fuse_core_slot((*entry)->partition, FUSE_TS)];
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Discard a failed mount and release both locks in reverse order.
 * @param  ctx Journals module context.
 * @param  db Selected TSDB handle under the storage lock.
 * @param  status Result of the protected operation.
 * @return Original operation status.
 ******************************************************************************/
static fuse_status_t fuse_journals_leave(fuse_journals_ctx_t* ctx, fuse_ts_ctx_t* db, fuse_status_t status)
{
  if(status == FUSE_IO || status == FUSE_INVALID)
  {
    ctx->owner[db - ctx->stores] = NULL;
    fuse_ts_close_locked(db);
  }
  fuse_core_leave();
  if(ctx->config->unlock) ctx->config->unlock();
  return status;
}

/*******************************************************************************
 * @brief  Check committed indices, payload bounds and fixed lengths in one pass.
 * @param  db Open database.
 * @param  entry Table descriptor.
 * @return FUSE_OK, FUSE_IO or FUSE_INVALID.
 ******************************************************************************/
static fuse_status_t fuse_journals_check(fuse_ts_ctx_t* db, const fuse_journal_t* entry)
{
  struct fdb_tsl record;
  uint32_t position = 0U;
  uint64_t previous = 0U;
  for(;;)
  {
    fdb_err_t error = fdb_tsl_step(db, position, false, &record);
    if(db->parent.fuse_io_error) return FUSE_IO;
    if(error != FDB_NO_ERR) return FUSE_INVALID;
    if(record.status == FDB_TSL_UNUSED) break;
    if(previous && (uint64_t)record.time != previous + 1U) return FUSE_INVALID;
    if(!(entry->flags & FUSE_JOURNALS_VARIABLE) && record.log_len != entry->size) return FUSE_INVALID;
    previous = (uint64_t)record.time;
    position = record.addr.index;
  }
  return previous == (uint64_t)db->last_time ? FUSE_OK : FUSE_INVALID;
}

/*******************************************************************************
 * @brief  Mount one journal and recover the last committed index.
 * @param  ctx Journals module context.
 * @param  id Application journal ID.
 * @param  report Storage diagnostics for this attempt.
 * @return FUSE_OK, FUSE_BUSY, FUSE_CONFIG, FUSE_SIZE, FUSE_IO, FUSE_INVALID, FUSE_NOT_READY or FUSE_UNKNOWN_ID.
 ******************************************************************************/
static fuse_status_t fuse_journals_open_ctx(fuse_journals_ctx_t* ctx, fuse_id_t id, fuse_storage_report_t* report)
{
  const fuse_journal_t* entry;
  fuse_ts_ctx_t* db;
  fuse_status_t status = fuse_journals_enter(ctx, id, &entry, &db);
  if(status != FUSE_OK) return status;
  const bool rollover = (entry->flags & FUSE_JOURNALS_ROLLOVER) != 0U;
  const bool rebuild = (entry->flags & FUSE_JOURNALS_REBUILD_CORRUPT) != 0U;
  status = fuse_ts_open_locked(db, entry->partition, entry->size, rollover, rebuild, report);
  if(status == FUSE_OK && (entry->flags & FUSE_JOURNALS_CHECK_ON_OPEN)) status = fuse_journals_check(db, entry);
  if(status == FUSE_OK && ++ctx->generation[db - ctx->stores] == 0U) ctx->generation[db - ctx->stores] = 1U;
  return fuse_journals_leave(ctx, db, status);
}

/*******************************************************************************
 * @brief  Release one mount while keeping the configured table.
 * @param  ctx Journals module context.
 * @param  id Application journal ID.
 * @return FUSE_OK, FUSE_NOT_READY, FUSE_UNKNOWN_ID or FUSE_BUSY.
 ******************************************************************************/
static fuse_status_t fuse_journals_close_ctx(fuse_journals_ctx_t* ctx, fuse_id_t id)
{
  const fuse_journal_t* entry;
  fuse_ts_ctx_t* db;
  fuse_status_t status = fuse_journals_enter(ctx, id, &entry, &db);
  if(status != FUSE_OK) return status;
  if(ctx->owner[db - ctx->stores]) return fuse_journals_leave(ctx, db, FUSE_BUSY);
  fuse_ts_close_locked(db);
  return fuse_journals_leave(ctx, db, FUSE_OK);
}

/*******************************************************************************
 * @brief  Commit one record using the next positive index.
 * @param  ctx Journals module context.
 * @param  id Application journal ID.
 * @param  data Payload copied synchronously into flash.
 * @param  size Exact record length or 1 to the configured maximum in bytes.
 * @param  index Optional output for the assigned index. Unchanged on failure.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_SIZE, FUSE_FULL, FUSE_IO, FUSE_INVALID, FUSE_NOT_READY, FUSE_UNKNOWN_ID or FUSE_BUSY.
 ******************************************************************************/
static fuse_status_t fuse_journals_append_ctx(fuse_journals_ctx_t* ctx, fuse_id_t id, const void* data, size_t size, uint64_t* index)
{
  if(!data) return FUSE_ARGUMENT;
  const fuse_journal_t* entry;
  fuse_ts_ctx_t* db;
  fuse_status_t status = fuse_journals_enter(ctx, id, &entry, &db);
  if(status != FUSE_OK) return status;
  if(!db->parent.init_ok) status = FUSE_NOT_READY;
  else if(!size || size > entry->size) status = FUSE_SIZE;
  else if(!(entry->flags & FUSE_JOURNALS_VARIABLE) && size != entry->size) status = FUSE_SIZE;
  else
  {
    if(ctx->owner[db - ctx->stores] && db->rollover)
    {
      fdb_err_t error = fdb_tsl_check_space(db, size);
      if(db->parent.fuse_io_error) status = FUSE_IO;
      else if(error == FDB_SAVED_FULL) status = FUSE_BUSY;
      else if(error != FDB_NO_ERR) status = FUSE_INVALID;
    }
    if(status == FUSE_OK) status = fuse_ts_append_locked(db, data, size, index);
    if(status == FUSE_IO || status == FUSE_INVALID || status == FUSE_VERIFY)
    {
      FUSE_LOGE("Journals", "Append failed for journal %u, status %d", (unsigned)id, (int)status);
    }
  }
  return fuse_journals_leave(ctx, db, status);
}

/*******************************************************************************
 * @brief  Read one complete record by absolute index.
 * @param  ctx Journals module context.
 * @param  id Application journal ID.
 * @param  index Positive index returned by append. Overwritten records return FUSE_ABSENT.
 * @param  out Destination buffer.
 * @param  capacity Available bytes. A short buffer receives no data.
 * @param  size Optional length in bytes on FUSE_OK or FUSE_SIZE.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_RANGE, FUSE_ABSENT, FUSE_SIZE, FUSE_INVALID, FUSE_IO, FUSE_NOT_READY, FUSE_UNKNOWN_ID or FUSE_BUSY.
 ******************************************************************************/
static fuse_status_t fuse_journals_read_ctx(fuse_journals_ctx_t* ctx, fuse_id_t id, uint64_t index, void* out, size_t capacity, size_t* size)
{
  if(!out) return FUSE_ARGUMENT;
  const fuse_journal_t* entry;
  fuse_ts_ctx_t* db;
  fuse_status_t status = fuse_journals_enter(ctx, id, &entry, &db);
  if(status != FUSE_OK) return status;
  size_t length = 0U;
  if(!db->parent.init_ok) status = FUSE_NOT_READY;
  else status = fuse_ts_read_locked(db, index, out, capacity, &length);
  if(status == FUSE_OK && !(entry->flags & FUSE_JOURNALS_VARIABLE) && length != entry->size) status = FUSE_INVALID;
  if(size && (status == FUSE_OK || status == FUSE_SIZE)) *size = length;
  return fuse_journals_leave(ctx, db, status);
}

/*******************************************************************************
 * @brief  Read the retained index interval and record count under one lock.
 * @param  ctx Journals module context.
 * @param  id Application journal ID.
 * @param  info Snapshot of the journal. All fields are zero when empty.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_IO, FUSE_INVALID, FUSE_NOT_READY, FUSE_UNKNOWN_ID or FUSE_BUSY.
 ******************************************************************************/
static fuse_status_t fuse_journals_info_ctx(fuse_journals_ctx_t* ctx, fuse_id_t id, fuse_journals_info_t* info)
{
  if(!info) return FUSE_ARGUMENT;
  const fuse_journal_t* entry;
  fuse_ts_ctx_t* db;
  fuse_status_t status = fuse_journals_enter(ctx, id, &entry, &db);
  if(status != FUSE_OK) return status;
  uint64_t first = 0U;
  if(!db->parent.init_ok) status = FUSE_NOT_READY;
  else status = fuse_ts_first_locked(db, &first);
  if(status == FUSE_OK)
  {
    info->first = first;
    info->last = (uint64_t)db->last_time;
    info->count = first ? (size_t)(info->last - first + 1U) : 0U;
  }
  return fuse_journals_leave(ctx, db, status);
}

/*******************************************************************************
 * @brief  Erase the open journal and restart its index at one.
 * @param  ctx Journals module context.
 * @param  id Application journal ID.
 * @return FUSE_OK, FUSE_IO, FUSE_NOT_READY, FUSE_UNKNOWN_ID or FUSE_BUSY.
 ******************************************************************************/
static fuse_status_t fuse_journals_clear_ctx(fuse_journals_ctx_t* ctx, fuse_id_t id)
{
  const fuse_journal_t* entry;
  fuse_ts_ctx_t* db;
  fuse_status_t status = fuse_journals_enter(ctx, id, &entry, &db);
  if(status != FUSE_OK) return status;
  if(!db->parent.init_ok) status = FUSE_NOT_READY;
  else if(ctx->owner[db - ctx->stores]) status = FUSE_BUSY;
  else status = fuse_ts_clear_locked(db);
  if(status == FUSE_OK && ++ctx->generation[db - ctx->stores] == 0U) ctx->generation[db - ctx->stores] = 1U;
  return fuse_journals_leave(ctx, db, status);
}

/*******************************************************************************
 * @brief  Open with diagnostics, including validation and lock failures.
 * @param  id Journal ID.
 * @param  report Optional output for this attempt.
 * @return Final mount status.
 ******************************************************************************/
fuse_status_t fuse_journals_open_report(fuse_id_t id, fuse_storage_report_t* report)
{
  fuse_storage_report_t result = fuse_core_report();
  result.status = fuse_journals_open_ctx(&journals_s, id, &result);
  if(result.status == FUSE_OK) FUSE_LOGI("Journals", "Opened journal %u", (unsigned)id);
  else FUSE_LOGE("Journals", "Open failed for journal %u, status %d", (unsigned)id, (int)result.status);
  if(report) *report = result;
  return result.status;
}

/*******************************************************************************
 * @brief  Fill a page using one physical cursor and an index check per record.
 * @param  db Locked journal.
 * @param  entry Descriptor of this journal.
 * @param  reader Position of the next requested index.
 * @param  page Output buffers.
 * @return FUSE_OK, FUSE_SIZE, FUSE_INVALID, FUSE_ABSENT or FUSE_IO.
 ******************************************************************************/
static fuse_status_t fuse_journals_page_locked(fuse_ts_ctx_t* db, const fuse_journal_t* entry, fuse_journals_reader_t* reader, fuse_journals_page_t* page)
{
  while(reader->next && page->count < page->limit)
  {
    struct fdb_tsl record;
    fdb_err_t error = fdb_tsl_step(db, reader->position, reader->reverse, &record);
    if(db->parent.fuse_io_error) return FUSE_IO;
    if(error != FDB_NO_ERR) return FUSE_INVALID;
    if(record.status != FDB_TSL_WRITE) return FUSE_ABSENT;
    // Appends between begin and the first reverse page are outside this snapshot.
    if(reader->reverse && reader->next == reader->last && (uint64_t)record.time > reader->last)
    {
      reader->position = record.addr.index;
      continue;
    }
    if((uint64_t)record.time != reader->next) return FUSE_ABSENT;
    if(!(entry->flags & FUSE_JOURNALS_VARIABLE) && record.log_len != entry->size) return FUSE_INVALID;
    if(record.log_len > page->capacity - page->bytes) return page->count ? FUSE_OK : FUSE_SIZE;

    struct fdb_blob blob =
    {
      .buf = (uint8_t*)page->data + page->bytes,
      .size = record.log_len,
      .saved = { .meta_addr = 0U, .addr = 0U, .len = 0U }
    };
    fdb_tsl_to_blob(&record, &blob);
    if(fdb_blob_read(&db->parent, &blob) != record.log_len) return FUSE_IO;
    if(page->sizes) page->sizes[page->count] = record.log_len;
    ++page->count;
    page->bytes += record.log_len;
    reader->position = record.addr.index;
    if(reader->reverse) reader->next = reader->next == reader->first ? 0U : reader->next - 1U;
    else reader->next = reader->next == reader->last ? 0U : reader->next + 1U;
  }
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Capture the retained range without holding a lock across calls.
 * @param  ctx Journals context.
 * @param  id Journal ID.
 * @param  reverse True to start with the newest record.
 * @param  protect Block rollover that would erase snapshot data until reader_end.
 * @param  reader Exclusive caller-owned state. Do not copy or move an active reader.
 * @return FUSE_OK, FUSE_BUSY if pinned, or an argument, state or storage error.
 ******************************************************************************/
static fuse_status_t fuse_journals_reader_begin_ctx(fuse_journals_ctx_t* ctx, fuse_id_t id, bool reverse, bool protect, fuse_journals_reader_t* reader)
{
  if(!reader) return FUSE_ARGUMENT;
  const fuse_journal_t* entry;
  fuse_ts_ctx_t* db;
  fuse_status_t status = fuse_journals_enter(ctx, id, &entry, &db);
  if(status != FUSE_OK) return status;
  const size_t slot = (size_t)(db - ctx->stores);
  if(!db->parent.init_ok) status = FUSE_NOT_READY;
  else if(protect && ctx->owner[slot]) status = FUSE_BUSY;
  for(size_t i = 0; i < FUSE_TS_PART_COUNT; ++i)
  {
    if(ctx->owner[i] == reader) status = FUSE_BUSY;
  }
  uint64_t first = 0U;
  if(status == FUSE_OK) status = fuse_ts_first_locked(db, &first);
  if(status == FUSE_OK)
  {
    reader->id = id;
    reader->first = first;
    reader->last = (uint64_t)db->last_time;
    reader->next = reverse ? reader->last : first;
    reader->position = 0U;
    reader->generation = ctx->generation[slot];
    reader->reverse = reverse;
    reader->protect = protect;
    if(protect) ctx->owner[slot] = reader;
  }
  return fuse_journals_leave(ctx, db, status);
}

/*******************************************************************************
 * @brief  Read consecutive complete records. Stop at the snapshot boundary.
 * @param  ctx Journals context.
 * @param  reader Active reader. Advances only past delivered records.
 * @param  page Caller buffers and limits. Check count and bytes even on a later error.
 * @return FUSE_OK with zero records at end, FUSE_SIZE if none fit, FUSE_ABSENT after rollover, or a state or storage error.
 ******************************************************************************/
static fuse_status_t fuse_journals_read_many_ctx(fuse_journals_ctx_t* ctx, fuse_journals_reader_t* reader, fuse_journals_page_t* page)
{
  if(!reader || !page) return FUSE_ARGUMENT;
  page->count = 0U;
  page->bytes = 0U;
  if(!page->data || !page->capacity || !page->limit) return FUSE_ARGUMENT;
  if(!reader->generation) return FUSE_NOT_READY;
  const fuse_journal_t* entry;
  fuse_ts_ctx_t* db;
  fuse_status_t status = fuse_journals_enter(ctx, reader->id, &entry, &db);
  if(status != FUSE_OK) return status;
  const size_t slot = (size_t)(db - ctx->stores);
  if(!db->parent.init_ok || ctx->generation[slot] != reader->generation) status = FUSE_NOT_READY;
  else if(reader->protect && ctx->owner[slot] != reader) status = FUSE_ACCESS;
  else if(!reader->protect && reader->next)
  {
    uint64_t first;
    status = fuse_ts_first_locked(db, &first);
    if(status == FUSE_OK && (reader->next < first || !first)) status = FUSE_ABSENT;
    // The sector containing the previous record may have rolled over.
    if(!reader->reverse && reader->next == first) reader->position = 0U;
  }
  if(status == FUSE_OK) status = fuse_journals_page_locked(db, entry, reader, page);
  return fuse_journals_leave(ctx, db, status);
}

/*******************************************************************************
 * @brief  Release overwrite protection and invalidate the cursor.
 * @param  ctx Journals context.
 * @param  reader Original state passed to reader_begin. Retry on FUSE_BUSY.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_BUSY or an access or state error.
 ******************************************************************************/
static fuse_status_t fuse_journals_reader_end_ctx(fuse_journals_ctx_t* ctx, fuse_journals_reader_t* reader)
{
  if(!reader) return FUSE_ARGUMENT;
  if(!reader->generation) return FUSE_NOT_READY;
  const fuse_journal_t* entry;
  fuse_ts_ctx_t* db;
  fuse_status_t status = fuse_journals_enter(ctx, reader->id, &entry, &db);
  if(status != FUSE_OK) return status;
  const size_t slot = (size_t)(db - ctx->stores);
  if(reader->protect && ctx->owner[slot] != reader) status = FUSE_ACCESS;
  else if(reader->protect) ctx->owner[slot] = NULL;
  reader->generation = 0U;
  return fuse_journals_leave(ctx, db, status);
}


/*******************************************************************************
 * Context wrappers
 ******************************************************************************/
fuse_status_t fuse_journals_init(const fuse_journals_config_t* config) { return fuse_journals_init_ctx(&journals_s, config); }
fuse_status_t fuse_journals_open(fuse_id_t id) { return fuse_journals_open_report(id, NULL); }

fuse_status_t fuse_journals_close(fuse_id_t id) { return fuse_journals_close_ctx(&journals_s, id); }
size_t fuse_journals_count(void) { return fuse_journals_count_ctx(&journals_s); }
const fuse_journal_t* fuse_journals_at(size_t index) { return fuse_journals_at_ctx(&journals_s, index); }
const fuse_journal_t* fuse_journals_find(fuse_id_t id) { return fuse_journals_find_ctx(&journals_s, id); }
fuse_status_t fuse_journals_append(fuse_id_t id, const void* data, size_t size, uint64_t* index) { return fuse_journals_append_ctx(&journals_s, id, data, size, index); }
fuse_status_t fuse_journals_read(fuse_id_t id, uint64_t index, void* out, size_t capacity, size_t* size) { return fuse_journals_read_ctx(&journals_s, id, index, out, capacity, size); }
fuse_status_t fuse_journals_get_info(fuse_id_t id, fuse_journals_info_t* info) { return fuse_journals_info_ctx(&journals_s, id, info); }
fuse_status_t fuse_journals_clear(fuse_id_t id) { return fuse_journals_clear_ctx(&journals_s, id); }
fuse_status_t fuse_journals_reader_begin(fuse_id_t id, bool reverse, bool protect, fuse_journals_reader_t* reader) { return fuse_journals_reader_begin_ctx(&journals_s, id, reverse, protect, reader); }
fuse_status_t fuse_journals_read_many(fuse_journals_reader_t* reader, fuse_journals_page_t* page) { return fuse_journals_read_many_ctx(&journals_s, reader, page); }
fuse_status_t fuse_journals_reader_end(fuse_journals_reader_t* reader) { return fuse_journals_reader_end_ctx(&journals_s, reader); }

#endif /* FUSE_USE_JOURNALS */
