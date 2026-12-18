/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_CFG_H
#define FUSE_CFG_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
#define FUSE_WRITE_GRAN           32U
#define FUSE_KV_MAX_VALUE         128U

#ifdef OVERLAP
#define TEST_OFFSET             4096U
#else
#define TEST_OFFSET             8192U
#endif

#define FUSE_USE_SIGNALS          0
#define FUSE_RETAINED
#define FDB_KV_CACHE_TABLE_SIZE 8
#define FDB_SECTOR_CACHE_TABLE_SIZE 2

#ifdef KV_ONLY
#define FUSE_USE_SETTINGS         0
#else
#define FUSE_USE_SETTINGS         1
#endif
#define FUSE_SETTINGS_MAX_COUNT   2U
#define FUSE_SETTINGS_MAX_VALUE   4U

// The FAL driver expects these two table initializers.
#define FAL_FLASH_DEV_TABLE { &test_internal_g, &test_external_g }

#define FUSE_PART_TABLE(PART)                                                                         \
  /*---[ID]-------------------[TYPE]----[NAME]----------[DEVICE]---------[OFFSET]--------[SIZE]----*/ \
  PART(FUSE_PART_DFU,         FUSE_KV,  "dfu",         "internal",      0U,                   8192U)  \
  PART(FUSE_PART_RAW,         FUSE_RAW, "raw",         "external",      8192U,                8192U)  \
  PART(FUSE_PART_ARCHIVE,     FUSE_KV,  "archive",     "external",      0U,                   8192U)  \
  PART(FUSE_PART_CONFIG,      FUSE_KV,  "config",      "internal",      TEST_OFFSET,          8192U)

/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions ('extern')
 ******************************************************************************/
extern const struct fal_flash_dev test_internal_g;
extern const struct fal_flash_dev test_external_g;

/*******************************************************************************
 * Global function prototypes (definition in C source)
 ******************************************************************************/
#endif /* FUSE_CFG_H */
