/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_SETTINGS_CONFIG_H
#define FUSE_SETTINGS_CONFIG_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
// Public declarations for application tables and consumers.
#include "fuse_core.h"

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
#if !FUSE_USE_SETTINGS
#error "Enable FUSE_USE_SETTINGS to include the settings API"
#endif
#if FUSE_SETTINGS_MAX_VALUE > FUSE_KV_MAX_VALUE
#error "FUSE_KV_MAX_VALUE must accommodate the largest setting"
#endif

#if FUSE_SETTINGS_MAX_COUNT < 1 || FUSE_SETTINGS_MAX_COUNT > 65535 || FUSE_SETTINGS_MAX_VALUE < 4 || FUSE_SETTINGS_MAX_VALUE > 65535
#error "Invalid FUSE_SETTINGS_MAX_COUNT or FUSE_SETTINGS_MAX_VALUE"
#endif

#define FUSE_SETTINGS_WORD_BITS 32U

/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Settings table and custom validation
 ******************************************************************************/
typedef bool (*fuse_settings_validator_t)(const void* bytes, size_t size, const void* user);

typedef struct
{
  fuse_id_t id;
  const char* key;
  uint8_t type;        // fuse_type_t or an application code from FUSE_TYPE_USER.
  uint8_t access;      // FUSE_RO, FUSE_WO or FUSE_RW.
  uint16_t size;       // Exact number of bytes stored in FlashDB.
  const void* initial; // Factory value with static lifetime.
  union
  {
    struct
    {
      int64_t min;
      int64_t max;
    } integer;
    struct
    {
      float min;
      float max;
    } real;
  } range;
  fuse_settings_validator_t validate; // Optional extra check. Required for application types.
  const void* user;                   // Third argument of validate(). Never persisted.
} fuse_settings_entry_t;

/*******************************************************************************
 * Consumer bindings and change notifications
 ******************************************************************************/
typedef struct
{
  fuse_id_t id;
  void* dest;
  size_t size;
} fuse_settings_field_t;

// Pass this set to fuse_changed() to check a setting by ID.
typedef struct
{
  uint32_t bits[(FUSE_SETTINGS_MAX_COUNT + FUSE_SETTINGS_WORD_BITS - 1U) / FUSE_SETTINGS_WORD_BITS];
} fuse_settings_changes_t;

typedef struct
{
  const fuse_settings_field_t* fields;
  size_t count;
  void (*apply)(const fuse_settings_changes_t* changes); // Once per affected consumer, after unlock.
} fuse_settings_consumer_t;

/*******************************************************************************
 * Partition, policies and module configuration
 ******************************************************************************/
typedef enum
{
  FUSE_SETTINGS_NONE               = 0U,
  FUSE_SETTINGS_PROVISIONING       = 1U << 0,
  FUSE_SETTINGS_RESET_OLDER_SCHEMA = 1U << 1, // Never downgrade a newer schema.
  FUSE_SETTINGS_REBUILD_CORRUPT    = 1U << 2, // Allow erasing an unreadable partition.
  FUSE_SETTINGS_FALLBACK           = 1U << 3, // Allow reads of RAM defaults after a failed open.
  FUSE_SETTINGS_REPAIR_ON_READ     = 1U << 4  // Restore missing or invalid keys on get.
} fuse_settings_flags_t;

typedef struct
{
  fuse_partition_t partition;
  const fuse_settings_entry_t* table;
  size_t count;

  const fuse_settings_consumer_t* const* consumers;
  size_t consumer_count;

  uint32_t version;
  uint32_t flags;             // Bitwise OR of fuse_settings_flags_t values.

  // Optional Settings lock. Use a separate mutex for shared storage or leave this pair NULL.
  bool (*lock)(void);
  void (*unlock)(void);
} fuse_settings_config_t;

/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions ('extern')
 ******************************************************************************/
/*******************************************************************************
 * Global function prototypes (definition in C source)
 ******************************************************************************/
#endif /* FUSE_SETTINGS_CONFIG_H */
