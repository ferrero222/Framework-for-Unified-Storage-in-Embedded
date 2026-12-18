/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_TS_INTERNAL_H
#define FUSE_TS_INTERNAL_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "fuse_cfg.h"

#if FUSE_USE_JOURNALS

#include "fuse_core_internal.h"

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
typedef struct fdb_tsdb fuse_ts_ctx_t;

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
 * @brief  Mount a journal or initialize verified blank media.
 * @param  db Selected TSDB handle under the storage lock.
 * @param  partition TS partition ID.
 * @param  size Maximum payload in bytes.
 * @param  rollover True to recycle the oldest sector when full.
 * @param  rebuild Permit replacement of a damaged journal.
 * @param  report Mount diagnostics.
 * @return FUSE_OK, FUSE_BUSY, FUSE_CONFIG, FUSE_SIZE, FUSE_INVALID or FUSE_IO.
 ******************************************************************************/
extern fuse_status_t fuse_ts_open_locked(fuse_ts_ctx_t* db, fuse_partition_t partition, size_t size, bool rollover, bool rebuild, fuse_storage_report_t* report);

/*******************************************************************************
 * @brief  Deinitialize the selected database and reset transient errors.
 * @param  db Selected TSDB handle under the storage lock.
 * @return None.
 ******************************************************************************/
extern void fuse_ts_close_locked(fuse_ts_ctx_t* db);

/*******************************************************************************
 * @brief  Commit the next index together with its payload.
 * @param  db Selected TSDB handle under the storage lock.
 * @param  data Source buffer.
 * @param  size Validated record length in bytes.
 * @param  index Optional committed index.
 * @return FUSE_OK, FUSE_FULL, FUSE_IO or FUSE_INVALID.
 ******************************************************************************/
extern fuse_status_t fuse_ts_append_locked(fuse_ts_ctx_t* db, const void* data, size_t size, uint64_t* index);

/*******************************************************************************
 * @brief  Read a single indexed payload without truncation.
 * @param  db Selected TSDB handle under the storage lock.
 * @param  index Absolute record index starting at one.
 * @param  out Destination buffer.
 * @param  capacity Available bytes.
 * @param  size Optional actual or required byte count.
 * @return FUSE_OK, FUSE_RANGE, FUSE_ABSENT, FUSE_INVALID, FUSE_SIZE or FUSE_IO.
 ******************************************************************************/
extern fuse_status_t fuse_ts_read_locked(fuse_ts_ctx_t* db, uint64_t index, void* out, size_t capacity, size_t* size);

/*******************************************************************************
 * @brief  Locate the oldest committed record.
 * @param  db Selected TSDB handle under the storage lock.
 * @param  first Receives the first retained index or zero when empty.
 * @return FUSE_OK, FUSE_IO or FUSE_INVALID.
 ******************************************************************************/
extern fuse_status_t fuse_ts_first_locked(fuse_ts_ctx_t* db, uint64_t* first);

/*******************************************************************************
 * @brief  Erase all sectors in the selected database.
 * @param  db Selected TSDB handle under the storage lock.
 * @return FUSE_OK or FUSE_IO.
 ******************************************************************************/
extern fuse_status_t fuse_ts_clear_locked(fuse_ts_ctx_t* db);

#endif /* FUSE_USE_JOURNALS */

#endif /* FUSE_TS_INTERNAL_H */
