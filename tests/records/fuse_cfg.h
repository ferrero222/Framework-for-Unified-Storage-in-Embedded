/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef TEST_RECORDS_CFG_H
#define TEST_RECORDS_CFG_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
#define FUSE_USE_SETTINGS         0
#define FUSE_USE_SIGNALS          0
#define FUSE_KV_MAX_VALUE         512U
#define FUSE_SENSORS_MAX_COUNT    2U

#if defined(COLLECTIONS_ONLY)
#define FUSE_USE_COLLECTIONS      1
#define FUSE_USE_SENSORS          0
#define FUSE_WRITE_GRAN           1U
#elif defined(SENSORS_ONLY)
#define FUSE_USE_COLLECTIONS      0
#define FUSE_USE_SENSORS          1
#define FUSE_WRITE_GRAN           1U
#else
#define FUSE_USE_COLLECTIONS      1
#define FUSE_USE_SENSORS          1
#define FUSE_WRITE_GRAN           32U
#endif

#define TEST_AREA_SIZE (16U * 1024U)
#define FAL_FLASH_DEV_TABLE { &test_nor }
#define FUSE_PART_TABLE(PART)                                                                         \
  /*---[ID]-------------------[TYPE]----[NAME]----------[DEVICE]---------[OFFSET]--------[SIZE]----*/ \
  PART(FUSE_PART_COLLECTIONS, FUSE_KV,  "collections", "nor",           0U,            TEST_AREA_SIZE)\
  PART(FUSE_PART_SENSORS,     FUSE_KV,  "sensors",     "nor",           TEST_AREA_SIZE,TEST_AREA_SIZE)\
  PART(FUSE_PART_EXTRA,       FUSE_KV,  "extra",       "nor",           2U * TEST_AREA_SIZE,TEST_AREA_SIZE)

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
#endif /* TEST_RECORDS_CFG_H */
