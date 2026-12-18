/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_SENSORS_H
#define FUSE_SENSORS_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "fuse_cfg.h"

#if FUSE_USE_SENSORS

#include "fuse_core.h"

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
#if FUSE_SENSORS_MAX_COUNT < 1
#error "Define FUSE_SENSORS_MAX_COUNT in fuse_cfg.h"
#endif

/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
typedef enum
{
  FUSE_SENSORS_NONE            = 0U,
  FUSE_SENSORS_REBUILD_CORRUPT = 1U << 0, // Permit replacement of a damaged partition.
  FUSE_SENSORS_SKIP_INVALID    = 1U << 1, // Ignore a malformed slot without deleting it.
  FUSE_SENSORS_REMOVE_INVALID  = 1U << 2  // Delete invalid records after a successful scan.
} fuse_sensors_flags_t;

typedef struct
{
  fuse_id_t id;
  const char* key; // Stable KV key for one sensor definition.
  size_t size;
  void* sensor;    // Private RAM mirror of the persistent definition.
  size_t signal_size;
  void* signal;    // Current measurement in RAM, never stored in Flash.
} fuse_sensor_slot_t;

typedef struct
{
  fuse_partition_t partition;
  const fuse_sensor_slot_t* table;
  size_t count;
  uint32_t flags;
  bool (*validate)(fuse_id_t id, const void* sensor, size_t size); // Optional pure check under lock.
  bool (*lock)(void);
  void (*unlock)(void);
} fuse_sensors_config_t;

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
extern fuse_status_t fuse_sensors_init(const fuse_sensors_config_t* config);

/*******************************************************************************
 * @brief  Open the partition and restore occupied slots.
 * @param  None.
 * @return FUSE_OK, FUSE_NOT_READY, FUSE_BUSY, FUSE_CONFIG or a storage error.
 * @note   Only verified blank media are formatted.
 ******************************************************************************/
extern fuse_status_t fuse_sensors_open(void);

/*******************************************************************************
 * @brief  Close the database and keep the partition reserved.
 * @param  None.
 * @return FUSE_OK, FUSE_NOT_READY or FUSE_BUSY.
 ******************************************************************************/
extern fuse_status_t fuse_sensors_close(void);

/*******************************************************************************
 * @brief  Count table entries, including unused slots.
 * @param  None.
 * @return Table length or zero before init.
 ******************************************************************************/
extern size_t fuse_sensors_count(void);

/*******************************************************************************
 * @brief  Get a table entry by position.
 * @param  index Zero-based table position.
 * @return Descriptor or NULL.
 ******************************************************************************/
extern const fuse_sensor_slot_t* fuse_sensors_at(size_t index);

/*******************************************************************************
 * @brief  Get a table entry by ID.
 * @param  id Application ID.
 * @return Descriptor or NULL.
 ******************************************************************************/
extern const fuse_sensor_slot_t* fuse_sensors_find(fuse_id_t id);

/*******************************************************************************
 * @brief  Save a sensor configuration and activate its slot after verification.
 * @param  id Slot ID.
 * @param  sensor Definition bytes.
 * @param  size Exact definition size.
 * @return FUSE_OK or an argument, ID, size, lock, state or storage error.
 * @note   An identical definition keeps the measurement. Replacing it resets the signal.
 ******************************************************************************/
extern fuse_status_t fuse_sensors_set(fuse_id_t id, const void* sensor, size_t size);

/*******************************************************************************
 * @brief  Get the saved sensor configuration from its RAM mirror.
 * @param  id Slot ID.
 * @param  out Destination.
 * @param  size Exact definition size.
 * @return FUSE_OK, FUSE_ABSENT or an argument, ID, size, lock or state error.
 ******************************************************************************/
extern fuse_status_t fuse_sensors_get(fuse_id_t id, void* out, size_t size);

/*******************************************************************************
 * @brief  Delete the stored definition and deactivate the signal.
 * @param  id Slot ID.
 * @return FUSE_OK, FUSE_ABSENT or an ID, lock, state or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_sensors_rem(fuse_id_t id);

/*******************************************************************************
 * @brief  Write the current measurement to RAM without accessing Flash.
 * @param  id Slot ID.
 * @param  value Measurement bytes.
 * @param  size Exact signal size.
 * @return FUSE_OK, FUSE_ABSENT or an argument, ID, size, lock or state error.
 * @note   The first write and subsequent byte changes advance the revision.
 ******************************************************************************/
extern fuse_status_t fuse_sensors_write(fuse_id_t id, const void* value, size_t size);

/*******************************************************************************
 * @brief  Read the current measurement and its optional change counter from RAM.
 * @param  id Slot ID.
 * @param  out Destination.
 * @param  size Exact signal size.
 * @param  revision Optional counter, zero until the first write.
 * @return FUSE_OK, FUSE_ABSENT or an argument, ID, size, lock or state error.
 * @note   A newly activated slot has a zero-filled signal. The counter restarts on open or replacement.
 ******************************************************************************/
extern fuse_status_t fuse_sensors_read(fuse_id_t id, void* out, size_t size, uint32_t* revision);

/*******************************************************************************
 * @brief  Open and report creation, recovery and record handling.
 * @param  report Optional diagnostics, initialized on every call.
 * @return The same status as open.
 ******************************************************************************/
extern fuse_status_t fuse_sensors_open_report(fuse_storage_report_t* report);

#endif /* FUSE_USE_SENSORS */

#endif /* FUSE_SENSORS_H */
