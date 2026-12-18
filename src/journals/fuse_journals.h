/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_JOURNALS_H
#define FUSE_JOURNALS_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "fuse_cfg.h"

#if FUSE_USE_JOURNALS

#include "fuse_core.h"

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
typedef enum
{
  FUSE_JOURNALS_NONE     = 0U,      // Exact length, stop when full.
  FUSE_JOURNALS_ROLLOVER = 1U << 0, // Replace the oldest sector when full.
  FUSE_JOURNALS_VARIABLE = 1U << 1, // Accept lengths from 1 to size.
  FUSE_JOURNALS_CHECK_ON_OPEN   = 1U << 2, // Check the entire retained index range.
  FUSE_JOURNALS_REBUILD_CORRUPT = 1U << 3  // Permit replacement after a structural mount failure.
} fuse_journals_flags_t;

typedef struct
{
  fuse_id_t id;
  fuse_partition_t partition;
  size_t size;
  uint32_t flags;
} fuse_journal_t;

typedef struct
{
  const fuse_journal_t* table;
  size_t count;
  bool (*lock)(void);
  void (*unlock)(void);
} fuse_journals_config_t;

typedef struct
{
  uint64_t first;
  uint64_t last;
  size_t count;
} fuse_journals_info_t;

// Reader state belongs to the caller. Keep it at a stable address until end.
typedef struct
{
  fuse_id_t id;
  uint64_t first;
  uint64_t last;
  uint64_t next;
  uint32_t position;
  uint32_t generation;
  bool reverse;
  bool protect;
} fuse_journals_reader_t;

typedef struct
{
  void* data;       // Packed payloads in traversal order.
  size_t capacity;  // Available bytes.
  size_t* sizes;    // Optional per-record lengths, at least limit entries.
  size_t limit;     // Maximum records per call.
  size_t count;     // Complete records returned.
  size_t bytes;     // Bytes occupied by complete records.
} fuse_journals_page_t;

/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions ('extern')
 ******************************************************************************/
/*******************************************************************************
 * Global function prototypes (definition in C source)
 ******************************************************************************/
/*******************************************************************************
 * @brief  Bind the immutable journal table before starting tasks.
 * @param  config Static configuration with one unique partition per journal.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_CONFIG or FUSE_BUSY.
 ******************************************************************************/
extern fuse_status_t fuse_journals_init(const fuse_journals_config_t* config);

/*******************************************************************************
 * @brief  Mount one journal and recover the last committed index.
 * @param  id Application journal ID.
 * @return FUSE_OK, FUSE_BUSY, FUSE_CONFIG, FUSE_SIZE, FUSE_IO, FUSE_INVALID, FUSE_NOT_READY or FUSE_UNKNOWN_ID.
 ******************************************************************************/
extern fuse_status_t fuse_journals_open(fuse_id_t id);

/*******************************************************************************
 * @brief  Release one mount while keeping the configured table.
 * @param  id Application journal ID.
 * @return FUSE_OK, FUSE_NOT_READY, FUSE_UNKNOWN_ID or FUSE_BUSY.
 ******************************************************************************/
extern fuse_status_t fuse_journals_close(fuse_id_t id);

/*******************************************************************************
 * @brief  Count configured journals.
 * @param  None.
 * @return Table length or zero before initialization.
 ******************************************************************************/
extern size_t fuse_journals_count(void);

/*******************************************************************************
 * @brief  Look up a journal by table position.
 * @param  index Zero-based table position.
 * @return Descriptor or NULL outside the table.
 ******************************************************************************/
extern const fuse_journal_t* fuse_journals_at(size_t index);

/*******************************************************************************
 * @brief  Look up a journal by application ID.
 * @param  id Application journal ID.
 * @return Descriptor or NULL before initialization or for an unknown ID.
 ******************************************************************************/
extern const fuse_journal_t* fuse_journals_find(fuse_id_t id);

/*******************************************************************************
 * @brief  Commit one record using the next positive index.
 * @param  id Application journal ID.
 * @param  data Payload copied synchronously into flash.
 * @param  size Exact record length or 1 to the configured maximum in bytes.
 * @param  index Optional output for the assigned index. Unchanged on failure.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_SIZE, FUSE_FULL, FUSE_IO, FUSE_INVALID, FUSE_NOT_READY, FUSE_UNKNOWN_ID or FUSE_BUSY.
 ******************************************************************************/
extern fuse_status_t fuse_journals_append(fuse_id_t id, const void* data, size_t size, uint64_t* index);

/*******************************************************************************
 * @brief  Read one complete record by absolute index.
 * @param  id Application journal ID.
 * @param  index Positive index returned by append. Overwritten records return FUSE_ABSENT.
 * @param  out Destination buffer.
 * @param  capacity Available bytes. A short buffer receives no data.
 * @param  size Optional length in bytes on FUSE_OK or FUSE_SIZE.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_RANGE, FUSE_ABSENT, FUSE_SIZE, FUSE_INVALID, FUSE_IO, FUSE_NOT_READY, FUSE_UNKNOWN_ID or FUSE_BUSY.
 ******************************************************************************/
extern fuse_status_t fuse_journals_read(fuse_id_t id, uint64_t index, void* out, size_t capacity, size_t* size);

/*******************************************************************************
 * @brief  Read the retained index interval and record count under one lock.
 * @param  id Application journal ID.
 * @param  info Snapshot of the journal. All fields are zero when empty.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_IO, FUSE_INVALID, FUSE_NOT_READY, FUSE_UNKNOWN_ID or FUSE_BUSY.
 ******************************************************************************/
extern fuse_status_t fuse_journals_get_info(fuse_id_t id, fuse_journals_info_t* info);

/*******************************************************************************
 * @brief  Erase the open journal and restart its index at one.
 * @param  id Application journal ID.
 * @return FUSE_OK, FUSE_IO, FUSE_NOT_READY, FUSE_UNKNOWN_ID or FUSE_BUSY.
 ******************************************************************************/
extern fuse_status_t fuse_journals_clear(fuse_id_t id);

/*******************************************************************************
 * @brief  Open and report creation, recovery and record handling.
 * @param  id Journal ID.
 * @param  report Optional diagnostics, initialized on every call.
 * @return The same status as open.
 ******************************************************************************/
extern fuse_status_t fuse_journals_open_report(fuse_id_t id, fuse_storage_report_t* report);

/*******************************************************************************
 * @brief  Capture the retained range without holding a lock across calls.
 * @param  id Journal ID.
 * @param  reverse True to start with the newest record.
 * @param  protect Block rollover that would erase snapshot data until reader_end.
 * @param  reader Exclusive caller-owned state. Do not copy or move an active reader.
 * @return FUSE_OK, FUSE_BUSY if pinned, or an argument, state or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_journals_reader_begin(fuse_id_t id, bool reverse, bool protect, fuse_journals_reader_t* reader);

/*******************************************************************************
 * @brief  Read consecutive complete records. Stop at the snapshot boundary.
 * @param  reader Active reader. Advances only past delivered records.
 * @param  page Caller buffers and limits. Check count and bytes even on a later error.
 * @return FUSE_OK with zero records at end, FUSE_SIZE if none fit, FUSE_ABSENT after rollover, or a state or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_journals_read_many(fuse_journals_reader_t* reader, fuse_journals_page_t* page);

/*******************************************************************************
 * @brief  Release overwrite protection and invalidate the cursor.
 * @param  reader Original state passed to reader_begin. Retry on FUSE_BUSY.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_BUSY or an access or state error.
 ******************************************************************************/
extern fuse_status_t fuse_journals_reader_end(fuse_journals_reader_t* reader);

#endif /* FUSE_USE_JOURNALS */

#endif /* FUSE_JOURNALS_H */
