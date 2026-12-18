/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_PORT_FAL_CFG_H
#define FUSE_PORT_FAL_CFG_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * SPI NOR
 ******************************************************************************/
// The board driver selects the SPI bus and chip select.
#define FAL_NOR_NAME                "nor"
#define FAL_NOR_ADDR                0U
#define FAL_NOR_SIZE                (8U * 1024U * 1024U)
#define FAL_NOR_SECTOR_SIZE         4096U
#define FAL_NOR_PAGE_SIZE           256U
#define FAL_NOR_WRITE_GRAN          1U
#define FAL_NOR_TIMEOUT_MS          1000U

/*******************************************************************************
 * I2C EEPROM
 ******************************************************************************/
// FAL sectors are logical units, writes use physical pages.
#define FAL_EEPROM_NAME             "eeprom"
#define FAL_EEPROM_ADDR             0U
#define FAL_EEPROM_SIZE             (32U * 1024U)
#define FAL_EEPROM_SECTOR_SIZE      1024U
#define FAL_EEPROM_PAGE_SIZE        64U
#define FAL_EEPROM_WRITE_GRAN       8U
#define FAL_EEPROM_TIMEOUT_MS       20U
#define FAL_EEPROM_I2C_ADDR         0x50U  // 7-bit bus address, 16-bit memory offsets.

/*******************************************************************************
 * FAL DEVICES
 ******************************************************************************/
#define FAL_FLASH_DEV_TABLE \
{                           \
  &fal_nor,                 \
  &fal_eeprom               \
}

/*******************************************************************************
 * FUSE PARTITIONS
 ******************************************************************************/
#define FUSE_PART_TABLE(PART)                                                                         \
  /*---[ID]-------------------[TYPE]----[NAME]----------[DEVICE]---------[OFFSET]--------[SIZE]----*/ \
  PART(FUSE_PART_SETTINGS,    FUSE_KV,  "settings",    FAL_EEPROM_NAME, 0L,             16U * 1024U)  \
  PART(FUSE_PART_DFU,         FUSE_RAW, "dfu",         FAL_NOR_NAME,    0L,             64U * 1024U)  \
  PART(FUSE_PART_COLLECTIONS, FUSE_KV,  "collections", FAL_NOR_NAME,    64L * 1024L,    64U * 1024U)  \
  PART(FUSE_PART_SENSORS,     FUSE_KV,  "sensors",     FAL_EEPROM_NAME, 16L * 1024L,    16U * 1024U)  \
  PART(FUSE_PART_SYSTEM,      FUSE_TS,  "system",      FAL_NOR_NAME,    128L * 1024L,   64U * 1024U)  \
  PART(FUSE_PART_BLACKBOX,    FUSE_TS,  "blackbox",    FAL_NOR_NAME,    192L * 1024L,  512U * 1024U)  \
  PART(FUSE_PART_DEBUG,       FUSE_TS,  "debug",       FAL_NOR_NAME,    704L * 1024L,   64U * 1024U)  \
  PART(FUSE_PART_CUSTOM,      FUSE_KV,  "custom",      FAL_NOR_NAME,    768L * 1024L,   64U * 1024U)  \
  PART(FUSE_PART_SCRATCH,     FUSE_RAW, "scratch",     FAL_NOR_NAME,    832L * 1024L,    4U * 1024U)  \

/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions ('extern')
 ******************************************************************************/
extern const struct fal_flash_dev fal_nor;
extern const struct fal_flash_dev fal_eeprom;

/*******************************************************************************
 * Global function prototypes (definition in C source)
 ******************************************************************************/
#endif /* FUSE_PORT_FAL_CFG_H */
