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
#include "fuse_fal_cfg.h"

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
///////////////////////FUSE DIAGNOSTICS/////////////////////////////////////////
// FUSE_LOG_NONE, FUSE_LOG_ERROR, FUSE_LOG_WARNING, FUSE_LOG_INFO, FUSE_LOG_DEBUG
#ifndef FUSE_LOG_LEVEL
#define FUSE_LOG_LEVEL FUSE_LOG_INFO
#endif

///////////////////////FLASHDB CONFIG///////////////////////////////////////////
// FlashDB uses one write granularity for all devices (1 or 32 bits).
#define FUSE_WRITE_GRAN             32U
#define FUSE_KV_MAX_VALUE           32U
#define FDB_KV_CACHE_TABLE_SIZE     8
#define FDB_SECTOR_CACHE_TABLE_SIZE 2

///////////////////////FUSE SIGNALS MODULE//////////////////////////////////////
#define FUSE_USE_SIGNALS  1
#define FUSE_RETAINED /* put here: __attribute__((section(".noinit"))) with a matching linker script*/

///////////////////////FUSE SETTINGS MODULE/////////////////////////////////////
#define FUSE_USE_SETTINGS        1
#define FUSE_SETTINGS_MAX_COUNT  10U
#define FUSE_SETTINGS_MAX_VALUE  32U

///////////////////////FUSE COLLECTIONS MODULE//////////////////////////////////
#define FUSE_USE_COLLECTIONS     1

///////////////////////FUSE SENSORS MODULE//////////////////////////////////////
#define FUSE_USE_SENSORS         1
#define FUSE_SENSORS_MAX_COUNT   32U

///////////////////////FUSE JOURNALS MODULE/////////////////////////////////////
#define FUSE_USE_JOURNALS        1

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
#endif /* FUSE_CFG_H */
