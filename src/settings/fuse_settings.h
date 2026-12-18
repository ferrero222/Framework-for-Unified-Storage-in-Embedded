/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_SETTINGS_H
#define FUSE_SETTINGS_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
// Public API. Includes all types needed by the application.
#include "fuse_settings_config.h"

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Startup and recovery results
 ******************************************************************************/
typedef enum
{
  FUSE_SETTINGS_CLOSED,
  FUSE_SETTINGS_READY,
  FUSE_SETTINGS_DEFAULTS_ONLY,
  FUSE_SETTINGS_FAILED
} fuse_settings_state_t;

// Metadata returned by fuse_settings_probe() without opening for writes.
typedef struct
{
  fuse_status_t schema_status;
  fuse_status_t provision_status;
  uint32_t version;
  bool compatible;
  bool provisioned;
} fuse_settings_probe_t;

// Outcome of fuse_settings_open(), including any repairs.
typedef struct
{
  fuse_settings_state_t state;
  fuse_status_t status;
  bool created;
  bool rebuilt;
  bool schema_written;
  bool repaired;
  uint16_t restored;
  bool recovered; // Storage recovery or successful repair of existing settings.
} fuse_settings_report_t;

/*******************************************************************************
 * Batch write input
 ******************************************************************************/
typedef struct
{
  fuse_id_t id;
  const void* data;
  size_t size;
} fuse_settings_write_t;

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
 * Initialization and storage
 ******************************************************************************/
/*******************************************************************************
 * @brief  Validate and bind a static configuration without accessing flash.
 * @param  config Application configuration with static lifetime.
 * @return FUSE_OK on success, FUSE_BUSY if Settings or the selected KV is open, otherwise FUSE_CONFIG.
 * @note   Bind before concurrent access. Failure preserves the previous partition and configuration.
 ******************************************************************************/
extern fuse_status_t fuse_settings_init(const fuse_settings_config_t* config);

/*******************************************************************************
 * @brief  Inspect schema and provisioning without writing or publishing.
 * @param  probe Caller-owned schema and provisioning result.
 * @return FUSE_OK for readable metadata or an argument, state, mount or I/O error.
 * @note   Requires a closed store. Check compatibility separately from readability.
 ******************************************************************************/
extern fuse_status_t fuse_settings_probe(fuse_settings_probe_t* probe);

/*******************************************************************************
 * @brief  Open storage and initialize consumers without invoking callbacks.
 * @param  report Optional startup result and repair counters.
 * @return FUSE_OK when ready or the original configuration, state or storage error.
 * @note   Close before retrying. The report distinguishes RAM fallback from failure.
 ******************************************************************************/
extern fuse_status_t fuse_settings_open(fuse_settings_report_t* report);

/*******************************************************************************
 * @brief  Close storage while retaining the application configuration.
 * @param  None.
 * @return FUSE_OK, FUSE_NOT_READY if unconfigured or FUSE_BUSY if the lock failed.
 ******************************************************************************/
extern fuse_status_t fuse_settings_close(void);

/*******************************************************************************
 * Read, write and reset
 ******************************************************************************/
/*******************************************************************************
 * @brief  Copy one externally readable setting.
 * @param  id Stable application setting ID.
 * @param  out Caller-owned result buffer.
 * @param  capacity Available destination bytes.
 * @return FUSE_OK or FUSE_DEFAULTED with data, otherwise an argument, access, state or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_settings_get(fuse_id_t id, void* out, size_t capacity);

/*******************************************************************************
 * @brief  Validate and persist a setting before publishing the verified bytes.
 * @param  id Stable application setting ID.
 * @param  value Source bytes in the declared setting representation.
 * @param  size Exact byte count.
 * @return FUSE_OK on success, including identical values, or a validation, state or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_settings_set(fuse_id_t id, const void* value, size_t size);

/*******************************************************************************
 * @brief  Validate a batch and commit each value in order.
 * @param  writes Immutable array of setting writes.
 * @param  count Number of entries in the request.
 * @param  completed Optional count of the verified prefix, including unchanged entries.
 * @param  deferred Optional zero-initialized accumulator for delayed callbacks.
 * @return FUSE_OK on full success or the first validation, state or storage error.
 * @note   A failure leaves the verified prefix committed. Apply deferred changes even on error.
 ******************************************************************************/
extern fuse_status_t fuse_settings_set_many(const fuse_settings_write_t* writes, size_t count, size_t* completed, fuse_settings_changes_t* deferred);

/*******************************************************************************
 * @brief  Clear provisioning and restore all managed defaults, including RO and WO.
 * @param  None.
 * @return FUSE_OK on success or the first state or storage error.
 * @note   Only managed keys are replaced. Earlier writes survive a later failure.
 ******************************************************************************/
extern fuse_status_t fuse_settings_restore_defaults(void);

/*******************************************************************************
 * Consumer updates
 ******************************************************************************/
/*******************************************************************************
 * @brief  Reload one registered consumer without calling its apply handler.
 * @param  consumer Registered consumer descriptor.
 * @return FUSE_OK or FUSE_DEFAULTED on success, otherwise an argument, state or read error.
 * @note   Earlier fields may already be loaded if a later read fails.
 ******************************************************************************/
extern fuse_status_t fuse_settings_load(const fuse_settings_consumer_t* consumer);

/*******************************************************************************
 * @brief  Test whether a setting changed for at least one consumer.
 * @param  changes Bit set indexed by table position.
 * @param  id Stable application setting ID.
 * @return True for a marked ID, false for missing or unknown IDs.
 ******************************************************************************/
extern bool fuse_changed(const fuse_settings_changes_t* changes, fuse_id_t id);

/*******************************************************************************
 * @brief  Consume a pending set and invoke each affected callback once.
 * @param  changes Pending changes cleared before callbacks run.
 * @return None.
 * @note   Callbacks run outside the flash lock and receive a temporary snapshot.
 ******************************************************************************/
extern void fuse_settings_apply(fuse_settings_changes_t* changes);

/*******************************************************************************
 * Provisioning
 ******************************************************************************/
/*******************************************************************************
 * @brief  Read the optional provisioning flag.
 * @param  out Receives the flag, cleared on failure.
 * @return FUSE_OK on success, FUSE_CONFIG if disabled or an argument, state or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_settings_provisioned_get(bool* out);

/*******************************************************************************
 * @brief  Store and verify the provisioning flag.
 * @param  value True when application provisioning is complete.
 * @return FUSE_OK on success, FUSE_CONFIG if disabled or a state or storage error.
 ******************************************************************************/
extern fuse_status_t fuse_settings_provisioned_set(bool value);

/*******************************************************************************
 * Table lookup and iteration
 ******************************************************************************/
/*******************************************************************************
 * @brief  Count all descriptors in the active configuration.
 * @param  None.
 * @return Number of settings, or zero before successful initialization.
 * @note   Does not open or read flash.
 ******************************************************************************/
extern size_t fuse_settings_count(void);

/*******************************************************************************
 * @brief  Get a descriptor by its position in the application table.
 * @param  index Zero-based position, independent of the setting ID.
 * @return Borrowed descriptor or NULL if unconfigured or out of range.
 * @note   Includes write-only entries. Use fuse_settings_get() to read a value.
 ******************************************************************************/
extern const fuse_settings_entry_t* fuse_settings_at(size_t index);

/*******************************************************************************
 * @brief  Look up a stable application ID.
 * @param  id Stable application setting ID.
 * @return Borrowed descriptor or NULL if unconfigured or unknown.
 ******************************************************************************/
extern const fuse_settings_entry_t* fuse_settings_find(fuse_id_t id);

#endif /* FUSE_SETTINGS_H */
