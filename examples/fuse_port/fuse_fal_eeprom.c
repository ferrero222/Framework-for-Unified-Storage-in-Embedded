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
#if FAL_EEPROM_ADDR % FAL_EEPROM_SECTOR_SIZE || FAL_EEPROM_SECTOR_SIZE % FAL_EEPROM_PAGE_SIZE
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
// Example BSP calls. Replace these declarations with the board's I2C EEPROM driver.
// Use a 16-bit memory address. Return true only on a complete transfer.
extern bool board_i2c_init(void);
extern bool board_eeprom_wait_ack(uint8_t device, uint32_t timeout_ms);
extern bool board_eeprom_read(uint8_t device, uint16_t address, uint8_t* data, size_t size);
extern bool board_eeprom_write_page(uint8_t device, uint16_t address, const uint8_t* data, size_t size);
extern bool board_eeprom_fill_page(uint8_t device, uint16_t address, uint8_t value, size_t size);

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Initialize the bus and check the device without modifying its contents.
 * @param  None.
 * @return Zero on success or a negative error.
 ******************************************************************************/
static int eeprom_init(void)
{
  if(!board_i2c_init()) return -1;
  return board_eeprom_wait_ack(FAL_EEPROM_I2C_ADDR, FAL_EEPROM_TIMEOUT_MS) ? 0 : -1;
}

/*******************************************************************************
 * @brief  Check the device window before adding the base address.
 * @param  offset Byte offset supplied by FAL, including the partition offset.
 * @param  size Requested byte count.
 * @return True if the entire request fits.
 ******************************************************************************/
static bool eeprom_range_valid(long offset, size_t size)
{
  if(offset < 0 || (size_t)offset > FAL_EEPROM_SIZE || size > INT_MAX) return false;
  return size <= FAL_EEPROM_SIZE - (size_t)offset;
}

/*******************************************************************************
 * @brief  Read from the device at the supplied offset.
 * @param  offset Device-relative byte offset.
 * @param  data Destination buffer.
 * @param  size Byte count.
 * @return Bytes read or a negative error.
 ******************************************************************************/
static int eeprom_read(long offset, uint8_t* data, size_t size)
{
  if(!data || !eeprom_range_valid(offset, size)) return -1;
  if(!size) return 0;
  const uint32_t address = FAL_EEPROM_ADDR + (uint32_t)offset;
  if(!board_eeprom_wait_ack(FAL_EEPROM_I2C_ADDR, FAL_EEPROM_TIMEOUT_MS)) return -1;
  if(!board_eeprom_read(FAL_EEPROM_I2C_ADDR, (uint16_t)address, data, size)) return -1;
  return (int)size;
}

/*******************************************************************************
 * @brief  Split writes at physical page boundaries and wait for each page.
 * @param  offset Device-relative byte offset.
 * @param  data Source buffer.
 * @param  size Byte count.
 * @return Bytes written or a negative error.
 ******************************************************************************/
static int eeprom_write(long offset, const uint8_t* data, size_t size)
{
  if(!data || !eeprom_range_valid(offset, size)) return -1;
  uint32_t address = FAL_EEPROM_ADDR + (uint32_t)offset;
  size_t remaining = size;

  while(remaining)
  {
    size_t chunk = FAL_EEPROM_PAGE_SIZE - address % FAL_EEPROM_PAGE_SIZE;
    if(chunk > remaining) chunk = remaining;

    if(!board_eeprom_write_page(FAL_EEPROM_I2C_ADDR, (uint16_t)address, data, chunk)) return -1;
    // ACK polling covers the EEPROM internal write cycle.
    if(!board_eeprom_wait_ack(FAL_EEPROM_I2C_ADDR, FAL_EEPROM_TIMEOUT_MS)) return -1;

    address += chunk;
    data += chunk;
    remaining -= chunk;
  }
  return (int)size;
}

/*******************************************************************************
 * @brief  Fill logical EEPROM sectors with the erased value expected by FlashDB.
 * @param  offset Sector-aligned device offset.
 * @param  size Whole number of sectors in bytes.
 * @return Bytes erased or a negative error.
 ******************************************************************************/
static int eeprom_erase(long offset, size_t size)
{
  if(!eeprom_range_valid(offset, size)) return -1;
  if(offset % FAL_EEPROM_SECTOR_SIZE || size % FAL_EEPROM_SECTOR_SIZE) return -1;

  // EEPROM has no sector erase. Send 0xFF for every byte, page by page.
  uint32_t address = FAL_EEPROM_ADDR + (uint32_t)offset;
  for(size_t i = 0; i < size; i += FAL_EEPROM_PAGE_SIZE)
  {
    if(!board_eeprom_fill_page(FAL_EEPROM_I2C_ADDR, (uint16_t)address, 0xFFU, FAL_EEPROM_PAGE_SIZE)) return -1;
    if(!board_eeprom_wait_ack(FAL_EEPROM_I2C_ADDR, FAL_EEPROM_TIMEOUT_MS)) return -1;
    address += FAL_EEPROM_PAGE_SIZE;
  }
  return (int)size;
}

/*******************************************************************************
 * FAL device descriptor
 ******************************************************************************/
const struct fal_flash_dev fal_eeprom =
{
  .name = FAL_EEPROM_NAME,
  .addr = FAL_EEPROM_ADDR,
  .len = FAL_EEPROM_SIZE,
  .blk_size = FAL_EEPROM_SECTOR_SIZE,
  .ops =
  {
    .init  = eeprom_init,
    .read  = eeprom_read,
    .write = eeprom_write,
    .erase = eeprom_erase
  },
  .write_gran = FAL_EEPROM_WRITE_GRAN
};
