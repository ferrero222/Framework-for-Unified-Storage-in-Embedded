/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_SIGNALS_H
#define FUSE_SIGNALS_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "fuse_cfg.h"
#include "fuse_types.h"

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
#if !FUSE_USE_SIGNALS
#error "Enable FUSE_USE_SIGNALS to include the signals API"
#endif

/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
typedef enum
{
  FUSE_SIGNALS_NONE        = 0U,     // Load defaults on every initialization.
  FUSE_SIGNALS_CHECK_MAGIC = 1U << 0 // Keep all values when the retained marker matches.
} fuse_signals_flags_t;

typedef struct
{
  fuse_id_t id;
  const char* name;
  uint8_t type;
  uint8_t access;
  uint16_t size;
  volatile void* value;   // Application-owned RAM.
  const void* initial;    // NULL selects zero-filled bytes on reset.
} fuse_signal_t;

typedef struct
{
  const fuse_signal_t* table;
  size_t count;
  uint32_t flags; // Bitwise OR of fuse_signals_flags_t values.
  bool (*lock)(void);
  void (*unlock)(void);
} fuse_signals_config_t;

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
 * @brief  Bind a static signal table before starting concurrent access.
 * @param  config Table and optional lock pair. Must outlive all calls.
 * @note   After an incompatible layout change, call fuse_signals_restore_defaults() after init.
 * @return FUSE_OK, FUSE_CONFIG, FUSE_ARGUMENT or FUSE_BUSY.
 ******************************************************************************/
extern fuse_status_t fuse_signals_init(const fuse_signals_config_t* config);

/*******************************************************************************
 * @brief  Force all signals to their initial values, including read-only fields.
 * @param  None.
 * @return FUSE_OK, FUSE_NOT_READY before initialization or FUSE_BUSY on lock failure.
 ******************************************************************************/
extern fuse_status_t fuse_signals_restore_defaults(void);

/*******************************************************************************
 * @brief  Count the registered signals.
 * @param  None.
 * @return Number of signals or zero before initialization.
 ******************************************************************************/
extern size_t fuse_signals_count(void);

/*******************************************************************************
 * @brief  Inspect a descriptor in table order.
 * @param  index Zero-based position.
 * @return Descriptor or NULL. Read the value via fuse_signals_get().
 ******************************************************************************/
extern const fuse_signal_t* fuse_signals_at(size_t index);

/*******************************************************************************
 * @brief  Look up a descriptor by ID.
 * @param  id Signal ID.
 * @return Descriptor or NULL. Read the value via fuse_signals_get().
 ******************************************************************************/
extern const fuse_signal_t* fuse_signals_find(fuse_id_t id);

/*******************************************************************************
 * @brief  Copy a readable signal under the application lock.
 * @param  id Signal ID.
 * @param  out Destination buffer.
 * @param  capacity Available bytes.
 * @return FUSE_OK, FUSE_NOT_READY, FUSE_ARGUMENT, FUSE_UNKNOWN_ID, FUSE_SIZE, FUSE_ACCESS or FUSE_BUSY.
 ******************************************************************************/
extern fuse_status_t fuse_signals_get(fuse_id_t id, void* out, size_t capacity);

/*******************************************************************************
 * @brief  Write a signal if its external access permits it.
 * @param  id Signal ID.
 * @param  value Source buffer.
 * @param  size Exact signal size.
 * @return FUSE_OK, FUSE_NOT_READY, FUSE_ARGUMENT, FUSE_UNKNOWN_ID, FUSE_SIZE, FUSE_RANGE, FUSE_ACCESS or FUSE_BUSY.
 ******************************************************************************/
extern fuse_status_t fuse_signals_set(fuse_id_t id, const void* value, size_t size);

/*******************************************************************************
 * @brief  Publish a measurement from its trusted producer, including read-only signals.
 * @param  id Signal ID.
 * @param  value Source buffer.
 * @param  size Exact signal size.
 * @return Same as set, without the external access check.
 ******************************************************************************/
extern fuse_status_t fuse_signals_publish(fuse_id_t id, const void* value, size_t size);

#endif /* FUSE_SIGNALS_H */
