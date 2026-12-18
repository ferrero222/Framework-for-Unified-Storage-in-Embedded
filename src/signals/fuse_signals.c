/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "fuse_log.h"
#include "fuse_cfg.h"

#if FUSE_USE_SIGNALS

#include "fuse_signals.h"
#include <string.h>

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
#define FUSE_SIGNALS_MAGIC 0x46555345U // ASCII "FUSE"

/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
// Startup must leave this word and the signal values intact on a retained boot.
static FUSE_RETAINED volatile uint32_t signals_magic_s;

static fuse_signals_config_t signals_s =
{
  .table = NULL,
  .count = 0U,
  .flags = FUSE_SIGNALS_NONE,
  .lock = NULL,
  .unlock = NULL
};

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Check that a descriptor matches the binary representation of its type.
 * @param  signal Table entry.
 * @return True for a supported type and size.
 ******************************************************************************/
static bool fuse_signal_size_valid(const fuse_signal_t* signal)
{
  switch(signal->type)
  {
    case FUSE_TYPE_BOOL:
    case FUSE_TYPE_U8:
    case FUSE_TYPE_I8:    return signal->size == 1U;
    case FUSE_TYPE_U16:
    case FUSE_TYPE_I16:   return signal->size == 2U;
    case FUSE_TYPE_U32:
    case FUSE_TYPE_I32:   return signal->size == 4U;
    case FUSE_TYPE_FLOAT: return signal->size == sizeof(float);
    case FUSE_TYPE_STRING:
    case FUSE_TYPE_BLOB:  return signal->size != 0U;
    default:              return signal->type >= FUSE_TYPE_USER && signal->size != 0U;
  }
}

/*******************************************************************************
 * @brief  Check a nonempty value of the expected size.
 * @param  signal Table entry.
 * @param  value Initial or proposed bytes.
 * @return False for an invalid boolean or an unterminated string.
 ******************************************************************************/
static bool fuse_signal_value_valid(const fuse_signal_t* signal, const void* value)
{
  if(signal->type == FUSE_TYPE_BOOL) return *(const uint8_t*)value <= 1U;
  if(signal->type == FUSE_TYPE_STRING) return memchr(value, 0, signal->size) != NULL;
  return true;
}

/*******************************************************************************
 * @brief  Update a RAM field while holding the signal lock.
 * @param  signal Destination descriptor.
 * @param  value Exact-size source or NULL for a zero-filled default.
 * @return None.
 ******************************************************************************/
static void fuse_signal_store(const fuse_signal_t* signal, const void* value)
{
  volatile uint8_t* dest = signal->value;
  const uint8_t* source = value;
  for(size_t i = 0; i < signal->size; ++i) dest[i] = source ? source[i] : 0U;
}

/*******************************************************************************
 * @brief  Restore all fields under the signal lock unless a valid marker permits reuse.
 * @param  config Validated signal configuration.
 * @param  force Ignore the retained marker for an explicit reset.
 * @return FUSE_OK, FUSE_NOT_READY or FUSE_BUSY. A busy lock leaves RAM unchanged.
 ******************************************************************************/
static fuse_status_t fuse_signals_defaults_ctx(const fuse_signals_config_t* config, bool force)
{
  if(!config->table) return FUSE_NOT_READY;
  if(config->lock && !config->lock()) return FUSE_BUSY;

  const bool retain = (config->flags & FUSE_SIGNALS_CHECK_MAGIC) != 0U;
  if(force || !retain || signals_magic_s != FUSE_SIGNALS_MAGIC)
  {
    // Invalidate first so an interrupted reset cannot leave a matching marker.
    signals_magic_s = 0U;
    for(size_t i = 0; i < config->count; ++i)
    {
      const fuse_signal_t* signal = &config->table[i];
      fuse_signal_store(signal, signal->initial);
    }
    if(retain) signals_magic_s = FUSE_SIGNALS_MAGIC;
    FUSE_LOGI("Signals", "Initialized %u signals from defaults", (unsigned)config->count);
  }
  else FUSE_LOGI("Signals", "Retained %u signals", (unsigned)config->count);

  if(config->unlock) config->unlock();
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Validate the complete table before changing any RAM field.
 * @param  ctx Active configuration.
 * @param  config Application table and lock callbacks.
 * @return FUSE_OK on success. A failed initialization leaves the previous binding intact.
 ******************************************************************************/
static fuse_status_t fuse_signals_init_ctx(fuse_signals_config_t* ctx, const fuse_signals_config_t* config)
{
  if(!config) return FUSE_ARGUMENT;
  if(config->flags & ~(uint32_t)FUSE_SIGNALS_CHECK_MAGIC) return FUSE_CONFIG;
  if(!config->table || !config->count) return FUSE_CONFIG;
  if((config->lock == NULL) != (config->unlock == NULL)) return FUSE_CONFIG;
  for(size_t i = 0; i < config->count; ++i)
  {
    const fuse_signal_t* signal = &config->table[i];
    if(!signal->name || !signal->name[0] || !signal->value) return FUSE_CONFIG;
    if(signal->access < FUSE_RO || signal->access > FUSE_RW) return FUSE_CONFIG;
    if(!fuse_signal_size_valid(signal)) return FUSE_CONFIG;
    if(signal->initial && !fuse_signal_value_valid(signal, signal->initial)) return FUSE_CONFIG;
    for(size_t j = 0; j < i; ++j)
    {
      const fuse_signal_t* other = &config->table[j];
      if(signal->id == other->id || !strcmp(signal->name, other->name)) return FUSE_CONFIG;
    }
  }

  fuse_status_t status = fuse_signals_defaults_ctx(config, false);
  if(status != FUSE_OK) return status;
  *ctx = *config;
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Find a signal without requiring dense IDs.
 * @param  ctx Active configuration.
 * @param  id Signal ID.
 * @return Matching descriptor or NULL.
 ******************************************************************************/
static const fuse_signal_t* fuse_signals_find_ctx(const fuse_signals_config_t* ctx, fuse_id_t id)
{
  for(size_t i = 0; i < ctx->count; ++i)
  {
    if(ctx->table[i].id == id) return &ctx->table[i];
  }
  return NULL;
}

/*******************************************************************************
 * @brief  Read a snapshot into the caller buffer.
 * @param  ctx Active configuration.
 * @param  id Signal ID.
 * @param  out Destination buffer.
 * @param  capacity Available bytes.
 * @return FUSE_OK after copying, otherwise an access, buffer, state or lock error.
 ******************************************************************************/
static fuse_status_t fuse_signals_get_ctx(const fuse_signals_config_t* ctx, fuse_id_t id, void* out, size_t capacity)
{
  if(!ctx->table) return FUSE_NOT_READY;
  if(!out) return FUSE_ARGUMENT;
  const fuse_signal_t* signal = fuse_signals_find_ctx(ctx, id);
  if(!signal) return FUSE_UNKNOWN_ID;
  if(!(signal->access & FUSE_RO)) return FUSE_ACCESS;
  if(capacity < signal->size) return FUSE_SIZE;
  if(ctx->lock && !ctx->lock()) return FUSE_BUSY;
  const volatile uint8_t* source = signal->value;
  uint8_t* dest = out;
  for(size_t i = 0; i < signal->size; ++i) dest[i] = source[i];
  if(ctx->unlock) ctx->unlock();
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Write a complete signal from the application or its producer.
 * @param  ctx Active configuration.
 * @param  id Signal ID.
 * @param  value Source buffer.
 * @param  size Exact signal size.
 * @param  publish True for a trusted producer.
 * @return FUSE_OK after copying, otherwise the signal remains unchanged.
 ******************************************************************************/
static fuse_status_t fuse_signals_set_ctx(const fuse_signals_config_t* ctx, fuse_id_t id, const void* value, size_t size, bool publish)
{
  if(!ctx->table) return FUSE_NOT_READY;
  if(!value) return FUSE_ARGUMENT;
  const fuse_signal_t* signal = fuse_signals_find_ctx(ctx, id);
  if(!signal) return FUSE_UNKNOWN_ID;
  if(!publish && !(signal->access & FUSE_WO)) return FUSE_ACCESS;
  if(size != signal->size) return FUSE_SIZE;
  if(!fuse_signal_value_valid(signal, value)) return FUSE_RANGE;
  if(ctx->lock && !ctx->lock()) return FUSE_BUSY;
  fuse_signal_store(signal, value);
  if(ctx->unlock) ctx->unlock();
  return FUSE_OK;
}

/*******************************************************************************
 * Public API
 ******************************************************************************/
fuse_status_t fuse_signals_init(const fuse_signals_config_t* config) { return fuse_signals_init_ctx(&signals_s, config); }
fuse_status_t fuse_signals_restore_defaults(void) { return fuse_signals_defaults_ctx(&signals_s, true); }
size_t fuse_signals_count(void) { return signals_s.count; }
const fuse_signal_t* fuse_signals_at(size_t index) { return index < signals_s.count ? &signals_s.table[index] : NULL; }
const fuse_signal_t* fuse_signals_find(fuse_id_t id) { return fuse_signals_find_ctx(&signals_s, id); }
fuse_status_t fuse_signals_get(fuse_id_t id, void* out, size_t capacity) { return fuse_signals_get_ctx(&signals_s, id, out, capacity); }
fuse_status_t fuse_signals_set(fuse_id_t id, const void* value, size_t size) { return fuse_signals_set_ctx(&signals_s, id, value, size, false); }
fuse_status_t fuse_signals_publish(fuse_id_t id, const void* value, size_t size) { return fuse_signals_set_ctx(&signals_s, id, value, size, true); }

#endif /* FUSE_USE_SIGNALS */
