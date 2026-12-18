/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_KV_H
#define FUSE_KV_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "fuse_core.h"

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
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
 * @brief  Open a user KVDB, creating it only if the entire partition is erased.
 * @param  id Partition ID from fuse_partition_t.
 * @return FUSE_OK, FUSE_BUSY, FUSE_ACCESS or a storage error.
 ******************************************************************************/
extern fuse_status_t fuse_kv_open(fuse_partition_t id);

/*******************************************************************************
 * @brief  Open an existing user KVDB without write, recovery or format.
 * @param  id Partition ID from fuse_partition_t.
 * @return FUSE_OK for a read-only handle, FUSE_EMPTY or an error.
 ******************************************************************************/
extern fuse_status_t fuse_kv_open_safe(fuse_partition_t id);

/*******************************************************************************
 * @brief  Read one exact-length value from an open user KVDB.
 * @param  id Partition ID from fuse_partition_t.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @param  out Destination buffer.
 * @param  size Expected byte count.
 * @return FUSE_OK, FUSE_ABSENT, FUSE_INVALID for a size mismatch or an error.
 ******************************************************************************/
extern fuse_status_t fuse_kv_read(fuse_partition_t id, const char* key, void* out, size_t size);

/*******************************************************************************
 * @brief  Write a value and verify its contents. Skip identical data.
 * @param  id Partition ID from fuse_partition_t.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @param  value Source buffer.
 * @param  size Byte count up to FUSE_KV_MAX_VALUE.
 * @return FUSE_OK on success, FUSE_ACCESS for read-only or reserved partitions, or an error.
 ******************************************************************************/
extern fuse_status_t fuse_kv_write(fuse_partition_t id, const char* key, const void* value, size_t size);

/*******************************************************************************
 * @brief  Read the stored value length without copying the payload.
 * @param  id User KV partition ID.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @param  size Receives the byte count on success.
 * @return FUSE_OK, FUSE_ABSENT, FUSE_ARGUMENT or an access or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_kv_size(fuse_partition_t id, const char* key, size_t* size);

/*******************************************************************************
 * @brief  Check whether a committed key exists.
 * @param  id User KV partition ID.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @param  exists Receives true for a present key or false for a missing key.
 * @return FUSE_OK for both presence and absence, otherwise an argument, access or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_kv_exists(fuse_partition_t id, const char* key, bool* exists);

/*******************************************************************************
 * @brief  Delete one key and verify its absence under the same lock.
 * @param  id User KV partition ID.
 * @param  key Nonempty, NUL-terminated FlashDB key.
 * @return FUSE_OK, FUSE_ABSENT, FUSE_ACCESS, FUSE_VERIFY or an argument or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_kv_remove(fuse_partition_t id, const char* key);

/*******************************************************************************
 * @brief  Erase all keys in one writable user KV partition and reopen it.
 * @param  id User KV partition ID.
 * @return FUSE_OK, FUSE_NOT_READY, FUSE_ACCESS or a storage error. A failed erase closes the handle.
 ******************************************************************************/
extern fuse_status_t fuse_kv_clear(fuse_partition_t id);

/*******************************************************************************
 * @brief  Release only the selected user KVDB.
 * @param  id Partition ID from fuse_partition_t.
 * @return FUSE_OK on success, FUSE_NOT_READY if closed or an access error.
 ******************************************************************************/
extern fuse_status_t fuse_kv_close(fuse_partition_t id);

/*******************************************************************************
 * @brief  Open a user KV partition with recovery diagnostics.
 * @param  id User partition ID.
 * @param  report Optional mount report.
 * @return Same status as fuse_kv_open.
 ******************************************************************************/
extern fuse_status_t fuse_kv_open_report(fuse_partition_t id, fuse_storage_report_t* report);

#endif /* FUSE_KV_H */
