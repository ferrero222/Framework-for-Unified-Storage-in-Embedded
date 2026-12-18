/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_TYPES_H
#define FUSE_TYPES_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
// Supply the element type with its qualifiers and the array name.
// The count is a constant expression in the defining translation unit.
#define FUSE_TABLE(type, name, ...)                              \
  type name[] = { __VA_ARGS__ };                                 \
  enum { name##_count = sizeof(name) / sizeof((name)[0]) }

/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
typedef uint16_t fuse_id_t;

typedef enum
{
  FUSE_OK,              // Operation completed successfully.
  FUSE_ARGUMENT,        // A required pointer is NULL or a call argument is invalid.
  FUSE_CONFIG,          // Invalid module configuration, table, partition map or feature selection.
  FUSE_BUSY,            // A lock is unavailable or the requested resource is already in use.
  FUSE_NOT_READY,       // The module or database is not ready for this operation.
  FUSE_UNKNOWN_ID,      // No entry in the configured table has this ID.
  FUSE_ACCESS,          // Access denied by permissions, read-only mode, partition type or ownership.
  FUSE_SIZE,            // Wrong value size, insufficient buffer or record too large.
  FUSE_RANGE,           // Index, byte range, alignment or proposed value is invalid.
  FUSE_DUPLICATE,       // The same setting ID appears twice in a write batch.
  FUSE_EMPTY,           // The entire partition is erased and contains no database.
  FUSE_ABSENT,          // Missing key, empty slot or journal index outside the retained history.
  FUSE_INVALID,         // Stored data failed a format, size or value check.
  FUSE_INCOMPATIBLE,    // The stored schema version is unsupported or its marker is missing or invalid.
  FUSE_NEEDS_RECOVERY,  // The database requires recovery before it can be used.
  FUSE_IO,              // Device initialization, read, write or erase failed.
  FUSE_FULL,            // No free collection slot or database space remains.
  FUSE_VERIFY,          // A write, erase or deletion could not be verified.
  FUSE_DEFAULTED        // Settings returned a default after repair or in RAM fallback mode.
} fuse_status_t;

typedef struct
{
  fuse_status_t status;
  bool created;        // Initialized an empty database.
  bool recovered;      // A retry, interrupted format or record repair succeeded.
  bool rebuilt;        // Replaced a nonempty damaged database by explicit request.
  size_t repaired;     // Restored records or sector headers.
  size_t removed;      // Invalid records deleted from storage.
  size_t skipped;      // Invalid records left on disk and excluded from RAM.
} fuse_storage_report_t;

typedef enum
{
  FUSE_RO = 1,
  FUSE_WO = 2,
  FUSE_RW = 3
} fuse_access_t;

typedef enum
{
  FUSE_TYPE_U8,
  FUSE_TYPE_U16,
  FUSE_TYPE_U32,
  FUSE_TYPE_I8,
  FUSE_TYPE_I16,
  FUSE_TYPE_I32,
  FUSE_TYPE_FLOAT,
  FUSE_TYPE_STRING,
  FUSE_TYPE_BLOB,
  FUSE_TYPE_BOOL,
  FUSE_TYPE_USER = 128
} fuse_type_t;

/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions ('extern')
 ******************************************************************************/
/*******************************************************************************
 * Global function prototypes (definition in C source)
 ******************************************************************************/
#endif /* FUSE_TYPES_H */
