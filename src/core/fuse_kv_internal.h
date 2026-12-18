/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_KV_INTERNAL_H
#define FUSE_KV_INTERNAL_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "fuse_core_internal.h"
#include "fuse_kv.h"

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
typedef struct
{
  size_t capacity;
  size_t remaining;
  size_t used;
} fuse_kv_budget_t;

typedef struct fdb_kvdb fuse_kv_ctx_t;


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
 * @brief  Calculate the FlashDB record size with word-aligned key and value.
 * @param  key Validated FlashDB key.
 * @param  size Value length in bytes.
 * @return Number of bytes occupied by a record including its header.
 ******************************************************************************/
extern size_t fuse_kv_record_size(const char* key, size_t size);

/*******************************************************************************
 * @brief  Bind a module before starting concurrent access.
 * @param  id Requested partition.
 * @param  store Module-owned handle, initially NULL. Rebinding releases the previous closed partition.
 * @return FUSE_OK, FUSE_BUSY or FUSE_CONFIG. Failure preserves the current binding.
 ******************************************************************************/
extern fuse_status_t fuse_kv_bind(fuse_partition_t id, fuse_kv_ctx_t** store);

/*******************************************************************************
 * @brief  Account for one complete record without splitting it across sectors.
 * @param  budget Current sector space and number of sectors used.
 * @param  key Validated key.
 * @param  size Stored value length.
 * @return False if the record cannot fit in a single sector.
 ******************************************************************************/
extern bool fuse_kv_budget_record(fuse_kv_budget_t* budget, const char* key, size_t size);

/*******************************************************************************
 * @brief  Check whether the key fits the FlashDB name field.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @return True if the key can be stored.
 ******************************************************************************/
extern bool fuse_kv_key_valid(const char* key);

/*******************************************************************************
 * @brief  Release a mounted partition under the shared lock.
 * @param  ctx Selected partition handle.
 * @return None.
 ******************************************************************************/
extern void fuse_kv_close_locked(fuse_kv_ctx_t* ctx);

/*******************************************************************************
 * @brief  Mount a validated partition under the shared lock.
 * @param  ctx Selected partition handle.
 * @param  part Validated FAL entry.
 * @param  probe Forbid writes during inspection.
 * @param  rebuild Allow erasing a structurally damaged database.
 * @param  result Receives creation and rebuild flags.
 * @return FUSE_OK or the first storage error.
 ******************************************************************************/
extern fuse_status_t fuse_kv_open_locked(fuse_kv_ctx_t* ctx, const struct fal_partition* part, bool probe, bool rebuild, fuse_storage_report_t* result);

/*******************************************************************************
 * @brief  Read one exact-length value under the shared lock.
 * @param  ctx Selected partition handle.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @param  out Destination buffer.
 * @param  size Expected byte count.
 * @return FUSE_OK or a lookup or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_kv_read_locked(fuse_kv_ctx_t* ctx, const char* key, void* out, size_t size);

/*******************************************************************************
 * @brief  Write and verify a value under the shared lock.
 * @param  ctx Selected partition handle.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @param  value Source buffer.
 * @param  size Byte count.
 * @return FUSE_OK or a validation or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_kv_write_locked(fuse_kv_ctx_t* ctx, const char* key, const void* value, size_t size);

/*******************************************************************************
 * @brief  Check one record using the shared readback buffer under the storage lock.
 * @param  ctx Open module partition.
 * @param  key Record key.
 * @param  size Expected value length.
 * @return FUSE_OK, FUSE_ABSENT, FUSE_INVALID or a storage error.
 ******************************************************************************/
extern fuse_status_t fuse_kv_check_locked(fuse_kv_ctx_t* ctx, const char* key, size_t size);

/*******************************************************************************
 * @brief  Check the stored size and content before deleting a record.
 * @param  ctx Open module partition.
 * @param  key Validated record key.
 * @param  size Expected value length.
 * @return FUSE_OK after verified removal, FUSE_ABSENT or a storage error.
 ******************************************************************************/
extern fuse_status_t fuse_kv_remove_locked(fuse_kv_ctx_t* ctx, const char* key, size_t size);

/*******************************************************************************
 * @brief  Delete a known key even when its stored size is invalid.
 * @param  ctx Locked writable database.
 * @param  key Previously checked key.
 * @return FUSE_OK or a storage error.
 ******************************************************************************/
extern fuse_status_t fuse_kv_delete_locked(fuse_kv_ctx_t* ctx, const char* key);

#endif /* FUSE_KV_INTERNAL_H */
