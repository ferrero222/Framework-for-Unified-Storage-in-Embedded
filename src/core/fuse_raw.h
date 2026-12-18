/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_RAW_H
#define FUSE_RAW_H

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
 * @brief  Read bytes from a RAW partition.
 * @param  id RAW partition ID.
 * @param  offset Byte offset relative to the partition start.
 * @param  out Destination buffer.
 * @param  size Nonzero byte count.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_ACCESS, FUSE_RANGE, FUSE_BUSY, FUSE_CONFIG or FUSE_IO.
 ******************************************************************************/
extern fuse_status_t fuse_raw_read(fuse_partition_t id, size_t offset, void* out, size_t size);

/*******************************************************************************
 * @brief  Program bytes directly without erasing or verifying the destination.
 * @param  id RAW partition ID.
 * @param  offset Byte offset relative to the partition start.
 * @param  data Source buffer.
 * @param  size Nonzero byte count. Both offset and size must match the device write unit.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_ACCESS, FUSE_RANGE, FUSE_BUSY, FUSE_CONFIG or FUSE_IO.
 ******************************************************************************/
extern fuse_status_t fuse_raw_write(fuse_partition_t id, size_t offset, const void* data, size_t size);

/*******************************************************************************
 * @brief  Erase complete sectors within a RAW partition.
 * @param  id RAW partition ID.
 * @param  offset Byte offset relative to the partition start.
 * @param  size Nonzero byte count. Both offset and size must be sector aligned.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_ACCESS, FUSE_RANGE, FUSE_BUSY, FUSE_CONFIG or FUSE_IO.
 ******************************************************************************/
extern fuse_status_t fuse_raw_erase(fuse_partition_t id, size_t offset, size_t size);

#endif /* FUSE_RAW_H */
