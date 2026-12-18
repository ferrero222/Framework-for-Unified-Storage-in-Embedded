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
#include "fal.h"
#include <stdbool.h>
#include <limits.h>

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
#if FAL_NOR_ADDR % FAL_NOR_SECTOR_SIZE || FAL_NOR_SECTOR_SIZE % FAL_NOR_PAGE_SIZE
#error "Align the device base to a sector and use whole pages per sector"
#endif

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
 * Board driver interface (pseudocode)
 ******************************************************************************/
// Example BSP calls. Replace these declarations with the board's SPI NOR driver.
// Each call reports success only after the complete SPI transaction.
extern bool board_nor_init(void);
extern bool board_nor_check_id(void);
extern bool board_nor_wait_ready(uint32_t timeout_ms);
extern bool board_nor_read(uint32_t address, uint8_t* data, size_t size);
extern bool board_nor_write_enable(void);
extern bool board_nor_page_program(uint32_t address, const uint8_t* data, size_t size);
extern bool board_nor_sector_erase(uint32_t address);

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Initialize the bus and check the device without modifying its contents.
 * @param  None.
 * @return Zero on success or a negative error.
 ******************************************************************************/
static int nor_init(void)
{
  if(!board_nor_init()) return -1;
  if(!board_nor_wait_ready(FAL_NOR_TIMEOUT_MS)) return -1;
  return board_nor_check_id() ? 0 : -1;
}

/*******************************************************************************
 * @brief  Check the device window before adding the base address.
 * @param  offset Byte offset supplied by FAL, including the partition offset.
 * @param  size Requested byte count.
 * @return True if the entire request fits.
 ******************************************************************************/
static bool nor_range_valid(long offset, size_t size)
{
  if(offset < 0 || (size_t)offset > FAL_NOR_SIZE || size > INT_MAX) return false;
  return size <= FAL_NOR_SIZE - (size_t)offset;
}

/*******************************************************************************
 * @brief  Read from the device at the supplied offset.
 * @param  offset Device-relative byte offset.
 * @param  data Destination buffer.
 * @param  size Byte count.
 * @return Bytes read or a negative error.
 ******************************************************************************/
static int nor_read(long offset, uint8_t* data, size_t size)
{
  if(!data || !nor_range_valid(offset, size)) return -1;
  if(!size) return 0;
  const uint32_t address = FAL_NOR_ADDR + (uint32_t)offset;
  if(!board_nor_wait_ready(FAL_NOR_TIMEOUT_MS)) return -1;
  if(!board_nor_read(address, data, size)) return -1;
  return (int)size;
}

/*******************************************************************************
 * @brief  Split writes at physical page boundaries and wait for each page.
 * @param  offset Device-relative byte offset.
 * @param  data Source buffer.
 * @param  size Byte count.
 * @return Bytes written or a negative error.
 ******************************************************************************/
static int nor_write(long offset, const uint8_t* data, size_t size)
{
  if(!data || !nor_range_valid(offset, size)) return -1;
  uint32_t address = FAL_NOR_ADDR + (uint32_t)offset;
  size_t remaining = size;

  while(remaining)
  {
    size_t chunk = FAL_NOR_PAGE_SIZE - address % FAL_NOR_PAGE_SIZE;
    if(chunk > remaining) chunk = remaining;

    // FlashDB requests erases separately. Never erase adjacent records here.
    if(!board_nor_wait_ready(FAL_NOR_TIMEOUT_MS)) return -1;
    if(!board_nor_write_enable()) return -1;
    if(!board_nor_page_program(address, data, chunk)) return -1;
    if(!board_nor_wait_ready(FAL_NOR_TIMEOUT_MS)) return -1;

    address += chunk;
    data += chunk;
    remaining -= chunk;
  }
  return (int)size;
}

/*******************************************************************************
 * @brief  Erase complete NOR sectors.
 * @param  offset Sector-aligned device offset.
 * @param  size Whole number of sectors in bytes.
 * @return Bytes erased or a negative error.
 ******************************************************************************/
static int nor_erase(long offset, size_t size)
{
  if(!nor_range_valid(offset, size)) return -1;
  if(offset % FAL_NOR_SECTOR_SIZE || size % FAL_NOR_SECTOR_SIZE) return -1;

  uint32_t address = FAL_NOR_ADDR + (uint32_t)offset;
  for(size_t i = 0; i < size; i += FAL_NOR_SECTOR_SIZE)
  {
    if(!board_nor_wait_ready(FAL_NOR_TIMEOUT_MS)) return -1;
    if(!board_nor_write_enable()) return -1;
    if(!board_nor_sector_erase(address)) return -1;
    if(!board_nor_wait_ready(FAL_NOR_TIMEOUT_MS)) return -1;
    address += FAL_NOR_SECTOR_SIZE;
  }
  return (int)size;
}

/*******************************************************************************
 * FAL device descriptor
 ******************************************************************************/
const struct fal_flash_dev fal_nor =
{
  .name = FAL_NOR_NAME,
  .addr = FAL_NOR_ADDR,
  .len = FAL_NOR_SIZE,
  .blk_size = FAL_NOR_SECTOR_SIZE,
  .ops =
  {
    .init  = nor_init,
    .read  = nor_read,
    .write = nor_write,
    .erase = nor_erase
  },
  .write_gran = FAL_NOR_WRITE_GRAN
};
