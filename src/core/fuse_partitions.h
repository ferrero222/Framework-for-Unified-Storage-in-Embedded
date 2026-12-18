/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_PARTITIONS_H
#define FUSE_PARTITIONS_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "fuse_cfg.h"

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
// Derive IDs and exact storage pool sizes from the application table.
#define FUSE_PART_ID(id, type, name, device, offset, size)  id,
#define FUSE_COUNT_KV(id, type, name, device, offset, size) + ((type) == FUSE_KV)
#define FUSE_COUNT_TS(id, type, name, device, offset, size) + ((type) == FUSE_TS)

/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
typedef enum
{
  FUSE_KV,
  FUSE_TS,
  FUSE_RAW
} fuse_partition_type_t;

typedef enum
{
  FUSE_PART_TABLE(FUSE_PART_ID)
  FUSE_PART_COUNT
} fuse_partition_t;

enum
{
  FUSE_KV_PART_COUNT = 0 FUSE_PART_TABLE(FUSE_COUNT_KV),
  FUSE_TS_PART_COUNT = 0 FUSE_PART_TABLE(FUSE_COUNT_TS)
};

#undef FUSE_PART_ID
#undef FUSE_COUNT_KV
#undef FUSE_COUNT_TS

/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions ('extern')
 ******************************************************************************/
/*******************************************************************************
 * Global function prototypes (definition in C source)
 ******************************************************************************/
#endif /* FUSE_PARTITIONS_H */
