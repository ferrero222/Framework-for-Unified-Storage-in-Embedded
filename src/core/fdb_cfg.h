/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_FDB_CFG_H
#define FUSE_FDB_CFG_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "fuse_log.h"
#include "fuse_cfg.h"

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
#if FUSE_KV_MAX_VALUE
#define FDB_USING_KVDB
#endif
#if FUSE_USE_JOURNALS
#define FDB_USING_TSDB
#define FDB_USING_TIMESTAMP_64BIT
#endif
#define FDB_USING_FAL_MODE
#define FDB_WRITE_GRAN FUSE_WRITE_GRAN
#if FDB_WRITE_GRAN != 32 && FDB_WRITE_GRAN != 1
#error "FUSE supports FlashDB write granularity 1 or 32 bits"
#endif
#ifndef FDB_KV_CACHE_TABLE_SIZE
#define FDB_KV_CACHE_TABLE_SIZE 8
#endif
#ifndef FDB_SECTOR_CACHE_TABLE_SIZE
#define FDB_SECTOR_CACHE_TABLE_SIZE 2
#endif
#define FDB_INFO(...) FUSE_LOGD("FlashDB", __VA_ARGS__)
#define FDB_PRINT(...) ((void)0)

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
#endif /* FUSE_FDB_CFG_H */
