/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_COLLECTIONS_H
#define FUSE_COLLECTIONS_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "fuse_cfg.h"

#if FUSE_USE_COLLECTIONS

#include "fuse_core.h"

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
typedef enum
{
  FUSE_COLLECTIONS_NONE            = 0U,
  FUSE_COLLECTIONS_REBUILD_CORRUPT = 1U << 0, // Permit replacement of a damaged partition.
  FUSE_COLLECTIONS_CHECK_ON_OPEN   = 1U << 1, // Check all occupied indices.
  FUSE_COLLECTIONS_REMOVE_INVALID  = 1U << 2  // Also remove wrong-size items after the scan.
} fuse_collections_flags_t;

typedef struct
{
  fuse_id_t id;
  const char* key; // Stable prefix. Each item occupies one KV record.
  size_t size;     // Exact number of bytes in one item.
  uint16_t capacity;
} fuse_collection_t;

typedef struct
{
  fuse_partition_t partition;
  const fuse_collection_t* table;
  size_t count;
  uint32_t flags;
  bool (*lock)(void);
  void (*unlock)(void);
} fuse_collections_config_t;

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
 * @brief  Bind the static table and reserve its partition before concurrent use.
 * @param  config Immutable configuration and table with static lifetime.
 * @return FUSE_OK, FUSE_CONFIG, FUSE_ARGUMENT or FUSE_BUSY. No flash access.
 ******************************************************************************/
extern fuse_status_t fuse_collections_init(const fuse_collections_config_t* config);

/*******************************************************************************
 * @brief  Check capacity and open the collection partition.
 * @param  None.
 * @return FUSE_OK, FUSE_NOT_READY, FUSE_BUSY, FUSE_CONFIG or a storage error.
 * @note   Only verified blank media are formatted.
 ******************************************************************************/
extern fuse_status_t fuse_collections_open(void);

/*******************************************************************************
 * @brief  Close the database and keep the partition reserved.
 * @param  None.
 * @return FUSE_OK, FUSE_NOT_READY or FUSE_BUSY.
 ******************************************************************************/
extern fuse_status_t fuse_collections_close(void);

/*******************************************************************************
 * @brief  Count declared collections, including empty ones.
 * @param  None.
 * @return Table length or zero before init.
 ******************************************************************************/
extern size_t fuse_collections_count(void);

/*******************************************************************************
 * @brief  Get a table entry by position.
 * @param  index Zero-based table position.
 * @return Descriptor or NULL.
 ******************************************************************************/
extern const fuse_collection_t* fuse_collections_at(size_t index);

/*******************************************************************************
 * @brief  Get a table entry by ID.
 * @param  id Application ID.
 * @return Descriptor or NULL.
 ******************************************************************************/
extern const fuse_collection_t* fuse_collections_find(fuse_id_t id);

/*******************************************************************************
 * @brief  Read one item.
 * @param  id Collection ID.
 * @param  index Zero-based item position.
 * @param  out Destination.
 * @param  size Exact item size.
 * @return FUSE_ABSENT for an unused index. FUSE_OK or an ID, range, size, argument, state, lock or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_collections_get(fuse_id_t id, uint16_t index, void* out, size_t size);

/*******************************************************************************
 * @brief  Insert or replace one item at an explicit index.
 * @param  id Collection ID.
 * @param  index Zero-based item position.
 * @param  value Source bytes.
 * @param  size Exact item size.
 * @return FUSE_OK or an ID, range, size, argument, state, lock or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_collections_set(fuse_id_t id, uint16_t index, const void* value, size_t size);

/*******************************************************************************
 * @brief  Remove one item without renumbering others.
 * @param  id Collection ID.
 * @param  index Zero-based item position.
 * @return FUSE_ABSENT for an unused index. FUSE_OK or an ID, range, size, argument, state, lock or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_collections_remove(fuse_id_t id, uint16_t index);

/*******************************************************************************
 * @brief  Write the first vacant item under a single lock.
 * @param  id Collection ID.
 * @param  value Source bytes.
 * @param  size Exact item size.
 * @param  index Receives the assigned position on success.
 * @return FUSE_FULL if no space remains. FUSE_OK or an ID, range, size, argument, state, lock or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_collections_add(fuse_id_t id, const void* value, size_t size, uint16_t* index);

/*******************************************************************************
 * @brief  Count occupied positions, including records after gaps.
 * @param  id Collection ID.
 * @param  count Receives the number of occupied items on success.
 * @return FUSE_OK or an argument, ID, state, lock or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_collections_get_count(fuse_id_t id, uint16_t* count);

/*******************************************************************************
 * @brief  Open and report creation, recovery and record handling.
 * @param  report Optional diagnostics, initialized on every call.
 * @return The same status as open.
 ******************************************************************************/
extern fuse_status_t fuse_collections_open_report(fuse_storage_report_t* report);

#endif /* FUSE_USE_COLLECTIONS */

#endif /* FUSE_COLLECTIONS_H */
