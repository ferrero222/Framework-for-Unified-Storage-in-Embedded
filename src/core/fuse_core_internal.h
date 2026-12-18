/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_CORE_INTERNAL_H
#define FUSE_CORE_INTERNAL_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "fuse_core.h"
#if FUSE_KV_MAX_VALUE || FUSE_USE_JOURNALS
#include "flashdb.h"
#endif
#include "fal.h"

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
#define FUSE_KV_HEADER_SIZE     (FDB_WRITE_GRAN == 32 ? 40U : 24U)
#define FUSE_SECTOR_HEADER_SIZE (FDB_WRITE_GRAN == 32 ? 36U : 16U)
#define FUSE_KV_RESERVE         (FUSE_SECTOR_HEADER_SIZE + FUSE_KV_HEADER_SIZE + FDB_KV_NAME_MAX + 1U)

/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
typedef bool (*fuse_empty_header_t)(const uint8_t* bytes, size_t size);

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
 * @brief  Map a partition ID to its zero-based position among partitions of one type.
 * @param  id Application partition ID.
 * @param  type Required storage type.
 * @return Compact pool index or FUSE_PART_COUNT for an invalid ID or wrong type.
 ******************************************************************************/
extern size_t fuse_core_slot(fuse_partition_t id, fuse_partition_type_t type);

/*******************************************************************************
 * @brief  Acquire the optional storage lock.
 * @param  None.
 * @return False when the caller must retry.
 ******************************************************************************/
extern bool fuse_core_enter(void);

/*******************************************************************************
 * @brief  Scan the partition under the shared storage lock.
 * @param  part Resolved FAL descriptor.
 * @return FUSE_EMPTY, FUSE_INVALID for nonblank memory or FUSE_IO.
 ******************************************************************************/
extern fuse_status_t fuse_core_scan(const struct fal_partition* part);

/*******************************************************************************
 * @brief  Release the shared storage lock.
 * @param  None.
 * @return None.
 ******************************************************************************/
extern void fuse_core_leave(void);

/*******************************************************************************
 * @brief  Resolve a partition while holding the storage lock.
 * @param  id Partition ID from fuse_partition_t.
 * @param  part Receives the validated FAL entry.
 * @param  sector Receives the erase size in bytes.
 * @return FUSE_OK or an initialization error.
 ******************************************************************************/
extern fuse_status_t fuse_core_resolve(fuse_partition_t id, const struct fal_partition** part, size_t* sector);

/*******************************************************************************
 * @brief  Start a new storage operation report.
 * @param  None.
 * @return An empty report with FUSE_OK status.
 ******************************************************************************/
extern fuse_storage_report_t fuse_core_report(void);

/*******************************************************************************
 * @brief  Check all bytes before authorizing a new database.
 * @param  part Validated partition descriptor.
 * @param  header Recognizer for empty headers of this database type.
 * @param  rebuild Explicit permission to discard damaged data.
 * @param  report Current mount report.
 * @return FUSE_OK, FUSE_NEEDS_RECOVERY, FUSE_IO or FUSE_VERIFY.
 ******************************************************************************/
extern fuse_status_t fuse_core_prepare_format(const struct fal_partition* part, fuse_empty_header_t header, bool rebuild, fuse_storage_report_t* report);

#endif /* FUSE_CORE_INTERNAL_H */
