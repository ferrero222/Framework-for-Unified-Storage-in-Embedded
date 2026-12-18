/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef TEST_JOURNALS_CFG_H
#define TEST_JOURNALS_CFG_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
#define FUSE_USE_JOURNALS 1
#ifdef JOURNALS_ONLY
#define FUSE_WRITE_GRAN 1U
#define FUSE_KV_MAX_VALUE 0U
#else
#define FUSE_WRITE_GRAN 32U
#define FUSE_KV_MAX_VALUE 64U
#endif

#define AREA 1536U
#define FAL_FLASH_DEV_TABLE { &test_nor }
#ifdef JOURNALS_ONLY
#define FUSE_PART_TABLE(PART) \
  PART(PART_RING, FUSE_TS, "ring", "nor", 0U,         AREA) \
  PART(PART_STOP, FUSE_TS, "stop", "nor", AREA,       AREA)
#else
#define FUSE_PART_TABLE(PART) \
  PART(PART_RING, FUSE_TS, "ring", "nor", 0U,         AREA) \
  PART(PART_KV,   FUSE_KV, "kv",   "nor", AREA,       AREA) \
  PART(PART_STOP, FUSE_TS, "stop", "nor", 2U * AREA,  AREA)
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
#endif /* TEST_JOURNALS_CFG_H */
