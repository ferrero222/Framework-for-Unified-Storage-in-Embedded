/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef TEST_CUSTOM_CFG_H
#define TEST_CUSTOM_CFG_H

/*******************************************************************************
 * Include files
 ******************************************************************************/


/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
#define TEST_SECTOR 1024U
#define FAL_FLASH_DEV_TABLE { &test_nor }

#ifdef RAW_ONLY
#define FUSE_KV_MAX_VALUE 0U
#define FUSE_USE_JOURNALS 0
#define FUSE_PART_TABLE(PART) \
  PART(PART_RAW, FUSE_RAW, "raw", "nor", TEST_SECTOR, TEST_SECTOR)
#else
#define FUSE_WRITE_GRAN   32U
#define FUSE_KV_MAX_VALUE 64U
#define FUSE_USE_JOURNALS 1
#define FUSE_PART_TABLE(PART) \
  PART(PART_HISTORY,     FUSE_TS,  "history", "nor", 2U * TEST_SECTOR, 4U * TEST_SECTOR) \
  PART(PART_RAW,         FUSE_RAW, "raw",     "nor",      TEST_SECTOR,      TEST_SECTOR) \
  PART(FUSE_PART_CUSTOM, FUSE_KV,  "custom",  "nor", 6U * TEST_SECTOR, 4U * TEST_SECTOR)
#endif

/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions ('extern')
 ******************************************************************************/
extern const struct fal_flash_dev test_nor;

/*******************************************************************************
 * Global function prototypes (definition in C source)
 ******************************************************************************/
#endif /* TEST_CUSTOM_CFG_H */
