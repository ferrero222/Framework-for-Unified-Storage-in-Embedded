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
#include "fuse_raw.h"
#include "fuse_core_internal.h"
#include <limits.h>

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
 * @brief  Check type and bounds under the shared storage lock.
 * @param  id RAW partition ID.
 * @param  offset Byte offset relative to the partition start.
 * @param  size Requested bytes.
 * @param  part Receives the partition while the lock is held.
 * @param  sector Receives the erase block size in bytes.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_ACCESS, FUSE_RANGE, FUSE_BUSY, FUSE_CONFIG or FUSE_IO.
 ******************************************************************************/
static fuse_status_t fuse_raw_enter(fuse_partition_t id, size_t offset, size_t size, const struct fal_partition** part, size_t* sector)
{
  if((unsigned)id >= FUSE_PART_COUNT || !size) return FUSE_ARGUMENT;
  if(fuse_core_slot(id, FUSE_RAW) == FUSE_PART_COUNT) return FUSE_ACCESS;
  if(!fuse_core_enter()) return FUSE_BUSY;
  fuse_status_t status = fuse_core_resolve(id, part, sector);
  if(status == FUSE_OK && (offset >= (*part)->len || size > (*part)->len - offset)) status = FUSE_RANGE;
  if(status != FUSE_OK) fuse_core_leave();
  return status;
}

/*******************************************************************************
 * @brief  Read bytes from a RAW partition.
 * @param  id RAW partition ID.
 * @param  offset Byte offset relative to the partition start.
 * @param  out Destination buffer.
 * @param  size Nonzero byte count.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_ACCESS, FUSE_RANGE, FUSE_BUSY, FUSE_CONFIG or FUSE_IO.
 ******************************************************************************/
fuse_status_t fuse_raw_read(fuse_partition_t id, size_t offset, void* out, size_t size)
{
  if(!out) return FUSE_ARGUMENT;
  const struct fal_partition* part;
  size_t sector;
  fuse_status_t status = fuse_raw_enter(id, offset, size, &part, &sector);
  if(status != FUSE_OK) return status;
  if(fal_partition_read(part, (uint32_t)offset, out, size) != (int)size) status = FUSE_IO;
  if(status == FUSE_IO) FUSE_LOGE("RAW", "Read failed in '%s' at offset %lu", part->name, (unsigned long)offset);
  fuse_core_leave();
  return status;
}

/*******************************************************************************
 * @brief  Program bytes directly without erasing or verifying the destination.
 * @param  id RAW partition ID.
 * @param  offset Byte offset relative to the partition start.
 * @param  data Source buffer.
 * @param  size Nonzero byte count. Both offset and size must match the device write unit.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_ACCESS, FUSE_RANGE, FUSE_BUSY, FUSE_CONFIG or FUSE_IO.
 ******************************************************************************/
fuse_status_t fuse_raw_write(fuse_partition_t id, size_t offset, const void* data, size_t size)
{
  if(!data) return FUSE_ARGUMENT;
  const struct fal_partition* part;
  size_t sector;
  fuse_status_t status = fuse_raw_enter(id, offset, size, &part, &sector);
  if(status != FUSE_OK) return status;
  const struct fal_flash_dev* device = fal_flash_device_find(part->flash_name);
  const size_t unit = device->write_gran <= CHAR_BIT ? 1U : device->write_gran / CHAR_BIT;
  if(offset % unit || size % unit) status = FUSE_RANGE;
  else if(fal_partition_write(part, (uint32_t)offset, data, size) != (int)size) status = FUSE_IO;
  if(status == FUSE_IO) FUSE_LOGE("RAW", "Write failed in '%s' at offset %lu", part->name, (unsigned long)offset);
  fuse_core_leave();
  return status;
}

/*******************************************************************************
 * @brief  Erase complete sectors within a RAW partition.
 * @param  id RAW partition ID.
 * @param  offset Byte offset relative to the partition start.
 * @param  size Nonzero byte count. Both offset and size must be sector aligned.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_ACCESS, FUSE_RANGE, FUSE_BUSY, FUSE_CONFIG or FUSE_IO.
 ******************************************************************************/
fuse_status_t fuse_raw_erase(fuse_partition_t id, size_t offset, size_t size)
{
  const struct fal_partition* part;
  size_t sector;
  fuse_status_t status = fuse_raw_enter(id, offset, size, &part, &sector);
  if(status != FUSE_OK) return status;
  if(offset % sector || size % sector) status = FUSE_RANGE;
  else if(fal_partition_erase(part, (uint32_t)offset, size) != (int)size) status = FUSE_IO;
  if(status == FUSE_IO) FUSE_LOGE("RAW", "Erase failed in '%s' at offset %lu", part->name, (unsigned long)offset);
  fuse_core_leave();
  return status;
}
