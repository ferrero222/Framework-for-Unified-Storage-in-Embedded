/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef TEST_FUSE_CFG_H
#define TEST_FUSE_CFG_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
#define FUSE_USE_SIGNALS          1
#define FUSE_RETAINED
#define FDB_KV_CACHE_TABLE_SIZE 8
#define FDB_SECTOR_CACHE_TABLE_SIZE 2
#define FUSE_USE_SETTINGS         1
#define FUSE_KV_MAX_VALUE         FUSE_SETTINGS_MAX_VALUE

#if defined(BADGE)
#define FUSE_SETTINGS_MAX_VALUE   32U
#define FUSE_SETTINGS_MAX_COUNT   2U
#define FUSE_WRITE_GRAN           32
#define FUSE_OFFSET               0x7000U
#define FUSE_LENGTH               0x4000U
#elif defined(LOGGER)
#define FUSE_SETTINGS_MAX_VALUE   192U
#define FUSE_SETTINGS_MAX_COUNT   96U
#define FUSE_WRITE_GRAN           1
#define FUSE_OFFSET               0x7F0000U
#define FUSE_LENGTH               65536U
#else
#define FUSE_SETTINGS_MAX_VALUE   192U
#define FUSE_SETTINGS_MAX_COUNT   96U
#define FUSE_WRITE_GRAN           32
#define FUSE_OFFSET               0U
#define FUSE_LENGTH               8192U
#endif

#define FAL_FLASH_DEV_TABLE { &test_device }
#define FUSE_PART_TABLE(PART)                                                                         \
  /*---[ID]-------------------[TYPE]----[NAME]----------[DEVICE]---------[OFFSET]--------[SIZE]----*/ \
  PART(FUSE_PART_SETTINGS,    FUSE_KV,  "settings",    "test",          FUSE_OFFSET,    FUSE_LENGTH)

/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions ('extern')
 ******************************************************************************/
extern const struct fal_flash_dev test_device;

/*******************************************************************************
 * Global function prototypes (definition in C source)
 ******************************************************************************/
#endif /* TEST_FUSE_CFG_H */
