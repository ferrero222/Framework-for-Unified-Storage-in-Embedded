/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_CORE_H
#define FUSE_CORE_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "fuse_partitions.h"
#include "fuse_types.h"

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
#if (FUSE_USE_SETTINGS || FUSE_USE_COLLECTIONS || FUSE_USE_SENSORS) && FUSE_KV_MAX_VALUE < 1
#error "Define FUSE_KV_MAX_VALUE in fuse_cfg.h"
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
/*******************************************************************************
 * Global function prototypes (definition in C source)
 ******************************************************************************/
/*******************************************************************************
 * @brief  Register one shared storage lock before concurrent access.
 * @param  lock Optional acquisition callback.
 * @param  unlock Matching release callback.
 * @return FUSE_CONFIG for an incomplete or conflicting pair, otherwise FUSE_OK.
 ******************************************************************************/
extern fuse_status_t fuse_core_set_lock(bool (*lock)(void), void (*unlock)(void));

/*******************************************************************************
 * @brief  Initialize FAL and validate the complete partition map without mounting a DB.
 * @param  None.
 * @return FUSE_OK on success, FUSE_BUSY, FUSE_IO or FUSE_CONFIG on failure.
 ******************************************************************************/
extern fuse_status_t fuse_core_init(void);

#endif /* FUSE_CORE_H */
