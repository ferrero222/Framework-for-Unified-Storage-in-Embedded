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

#if FUSE_USE_SENSORS

#include "fuse_sensors.h"
#include "fuse_kv_internal.h"
#include <string.h>

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
typedef struct
{
  const fuse_sensors_config_t* config;
  fuse_kv_ctx_t* store;
  bool open_f;
  bool active[FUSE_SENSORS_MAX_COUNT];
  uint32_t revision[FUSE_SENSORS_MAX_COUNT];
} fuse_sensors_ctx_t;

/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
static fuse_sensors_ctx_t sensors_s =
{
  .config = NULL,
  .store = NULL,
  .open_f = false,
  .active = {false},
  .revision = {0U}
};

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Look up a descriptor by its application ID.
 * @param  ctx Module context.
 * @param  id Application ID.
 * @return Descriptor or NULL if unbound or unknown.
 ******************************************************************************/
static const fuse_sensor_slot_t* fuse_sensors_find_ctx(const fuse_sensors_ctx_t* ctx, fuse_id_t id)
{
  if(!ctx->config) return NULL;
  for(size_t i = 0; i < ctx->config->count; ++i)
  {
    if(ctx->config->table[i].id == id) return &ctx->config->table[i];
  }
  return NULL;
}

/*******************************************************************************
 * @brief  Count declared table entries.
 * @param  ctx Module context.
 * @return Entry count or zero before binding.
 ******************************************************************************/
static size_t fuse_sensors_count_ctx(const fuse_sensors_ctx_t* ctx)
{
  return ctx->config ? ctx->config->count : 0U;
}

/*******************************************************************************
 * @brief  Look up a descriptor by table position.
 * @param  ctx Module context.
 * @param  index Zero-based table position.
 * @return Descriptor or NULL for an invalid position.
 ******************************************************************************/
static const fuse_sensor_slot_t* fuse_sensors_at_ctx(const fuse_sensors_ctx_t* ctx, size_t index)
{
  return index < fuse_sensors_count_ctx(ctx) ? &ctx->config->table[index] : NULL;
}

/*******************************************************************************
 * @brief  Lock the module before the shared storage.
 * @param  ctx Bound module context.
 * @return FUSE_OK, FUSE_NOT_READY or FUSE_BUSY. Failure holds no lock.
 ******************************************************************************/
static fuse_status_t fuse_sensors_enter(const fuse_sensors_ctx_t* ctx)
{
  if(!ctx->config) return FUSE_NOT_READY;
  if(ctx->config->lock && !ctx->config->lock()) return FUSE_BUSY;
  if(fuse_core_enter()) return FUSE_OK;
  if(ctx->config->unlock) ctx->config->unlock();
  return FUSE_BUSY;
}

/*******************************************************************************
 * @brief  Release storage and module locks in reverse order.
 * @param  ctx Locked module context.
 * @return None.
 ******************************************************************************/
static void fuse_sensors_leave(const fuse_sensors_ctx_t* ctx)
{
  fuse_core_leave();
  if(ctx->config->unlock) ctx->config->unlock();
}

/*******************************************************************************
 * @brief  Check two RAM ranges without adding to the starting address.
 * @param  a First buffer.
 * @param  a_size First byte count.
 * @param  b Second buffer.
 * @param  b_size Second byte count.
 * @return True if any bytes overlap.
 ******************************************************************************/
static bool fuse_sensors_overlap(const void* a, size_t a_size, const void* b, size_t b_size)
{
  const uintptr_t left = (uintptr_t)a;
  const uintptr_t right = (uintptr_t)b;
  return left <= right ? right - left < a_size : left - right < b_size;
}

/*******************************************************************************
 * @brief  Validate a slot and its RAM buffers against all previous slots.
 * @param  table Static descriptors.
 * @param  index Slot under validation.
 * @return False for invalid sizes, duplicate IDs or keys, or shared RAM.
 ******************************************************************************/
static bool fuse_sensors_valid_slot(const fuse_sensor_slot_t* table, size_t index)
{
  const fuse_sensor_slot_t* slot = &table[index];
  if(!fuse_kv_key_valid(slot->key) || !slot->sensor || !slot->signal) return false;
  if(!slot->size || slot->size > FUSE_KV_MAX_VALUE || !slot->signal_size) return false;
  if(fuse_sensors_overlap(slot->sensor, slot->size, slot->signal, slot->signal_size)) return false;
  for(size_t i = 0; i < index; ++i)
  {
    const fuse_sensor_slot_t* other = &table[i];
    if(slot->id == other->id || !strcmp(slot->key, other->key)) return false;
    if(fuse_sensors_overlap(slot->sensor, slot->size, other->sensor, other->size)) return false;
    if(fuse_sensors_overlap(slot->sensor, slot->size, other->signal, other->signal_size)) return false;
    if(fuse_sensors_overlap(slot->signal, slot->signal_size, other->sensor, other->size)) return false;
    if(fuse_sensors_overlap(slot->signal, slot->signal_size, other->signal, other->signal_size)) return false;
  }
  return true;
}

/*******************************************************************************
 * @brief  Validate all slots before reserving a partition.
 * @param  ctx Module context.
 * @param  config Static application configuration.
 * @return FUSE_OK or an argument, configuration or ownership error.
 ******************************************************************************/
static fuse_status_t fuse_sensors_init_ctx(fuse_sensors_ctx_t* ctx, const fuse_sensors_config_t* config)
{
  if(!config) return FUSE_ARGUMENT;
  const uint32_t supported = FUSE_SENSORS_REBUILD_CORRUPT | FUSE_SENSORS_SKIP_INVALID | FUSE_SENSORS_REMOVE_INVALID;
  if(config->flags & ~supported) return FUSE_CONFIG;
  if(!config->table || !config->count || config->count > FUSE_SENSORS_MAX_COUNT) return FUSE_CONFIG;
  if((config->lock == NULL) != (config->unlock == NULL)) return FUSE_CONFIG;
  for(size_t i = 0; i < config->count; ++i)
  {
    if(!fuse_sensors_valid_slot(config->table, i)) return FUSE_CONFIG;
  }
  fuse_status_t status = fuse_kv_bind(config->partition, &ctx->store);
  if(status == FUSE_OK) ctx->config = config;
  return status;
}

/*******************************************************************************
 * @brief  Start a fresh measurement lifetime or empty the slot.
 * @param  ctx Locked module context.
 * @param  index Valid table position.
 * @param  active True when a verified definition is already in RAM.
 * @return None.
 ******************************************************************************/
static void fuse_sensors_reset_slot(fuse_sensors_ctx_t* ctx, size_t index, bool active)
{
  const fuse_sensor_slot_t* slot = &ctx->config->table[index];
  if(!active) memset(slot->sensor, 0, slot->size);
  memset(slot->signal, 0, slot->signal_size);
  ctx->revision[index] = 0U;
  ctx->active[index] = active;
}

/*******************************************************************************
 * @brief  Discard all RAM state, including a partially restored table.
 * @param  ctx Locked module context.
 * @return None.
 ******************************************************************************/
static void fuse_sensors_close_locked(fuse_sensors_ctx_t* ctx)
{
  ctx->open_f = false;
  fuse_kv_close_locked(ctx->store);
  for(size_t i = 0; i < ctx->config->count; ++i) fuse_sensors_reset_slot(ctx, i, false);
}

/*******************************************************************************
 * @brief  Budget one definition per slot and leave one sector for garbage collection.
 * @param  ctx Locked context.
 * @param  report Receives database recovery information.
 * @return FUSE_OK or a map, capacity or storage error.
 ******************************************************************************/
static fuse_status_t fuse_sensors_mount(const fuse_sensors_ctx_t* ctx, fuse_storage_report_t* report)
{
  const struct fal_partition* part;
  size_t sector;
  fuse_status_t status = fuse_core_resolve(ctx->config->partition, &part, &sector);
  if(status != FUSE_OK) return status;

  const size_t capacity = sector - FUSE_KV_RESERVE;
  fuse_kv_budget_t budget = { .capacity = capacity, .remaining = capacity, .used = 1U };
  for(size_t i = 0; i < ctx->config->count; ++i)
  {
    const fuse_sensor_slot_t* slot = &ctx->config->table[i];
    if(!fuse_kv_budget_record(&budget, slot->key, slot->size) || budget.used >= part->len / sector) return FUSE_CONFIG;
  }

  return fuse_kv_open_locked(ctx->store, part, false, (ctx->config->flags & FUSE_SENSORS_REBUILD_CORRUPT) != 0U, report);
}

/*******************************************************************************
 * @brief  Restore definitions and enable RAM signals only for occupied slots.
 * @param  ctx Bound context.
 * @param  report Storage diagnostics for this attempt.
 * @return FUSE_OK or a state, lock, configuration or storage error.
 ******************************************************************************/
static fuse_status_t fuse_sensors_open_ctx(fuse_sensors_ctx_t* ctx, fuse_storage_report_t* report)
{
  fuse_status_t status = fuse_sensors_enter(ctx);
  if(status != FUSE_OK) return status;
  if(ctx->open_f)
  {
    fuse_sensors_leave(ctx);
    return FUSE_BUSY;
  }

  bool invalid[FUSE_SENSORS_MAX_COUNT] = {false};
  status = fuse_sensors_mount(ctx, report);
  for(size_t i = 0; status == FUSE_OK && i < ctx->config->count; ++i)
  {
    const fuse_sensor_slot_t* slot = &ctx->config->table[i];
    status = fuse_kv_read_locked(ctx->store, slot->key, slot->sensor, slot->size);
    if(status == FUSE_OK && ctx->config->validate && !ctx->config->validate(slot->id, slot->sensor, slot->size)) status = FUSE_INVALID;
    if(status == FUSE_INVALID && (ctx->config->flags & (FUSE_SENSORS_SKIP_INVALID | FUSE_SENSORS_REMOVE_INVALID)))
    {
      fuse_sensors_reset_slot(ctx, i, false);
      FUSE_LOGW("Sensors", "Invalid description in slot %u", (unsigned)slot->id);
      invalid[i] = true;
      ++report->skipped;
      status = FUSE_OK;
    }
    else if(status == FUSE_OK) fuse_sensors_reset_slot(ctx, i, true);
    else if(status == FUSE_ABSENT)
    {
      fuse_sensors_reset_slot(ctx, i, false);
      status = FUSE_OK;
    }
  }
  for(size_t i = 0; status == FUSE_OK && i < ctx->config->count; ++i)
  {
    if(!invalid[i]) continue;
    if(!(ctx->config->flags & FUSE_SENSORS_REMOVE_INVALID)) continue;
    status = fuse_kv_delete_locked(ctx->store, ctx->config->table[i].key);
    if(status == FUSE_OK)
    {
      --report->skipped;
      ++report->removed;
      FUSE_LOGW("Sensors", "Removed invalid slot %u", (unsigned)ctx->config->table[i].id);
      report->recovered = true;
    }
  }
  if(status == FUSE_OK)
  {
    ctx->open_f = true;
    FUSE_LOGI("Sensors", "Opened %u slots, skipped %u, removed %u", (unsigned)ctx->config->count,
              (unsigned)report->skipped, (unsigned)report->removed);
  }
  else fuse_sensors_close_locked(ctx);
  fuse_sensors_leave(ctx);
  return status;
}

/*******************************************************************************
 * @brief  Close the database and deactivate all runtime signals.
 * @param  ctx Bound context.
 * @return FUSE_OK, FUSE_BUSY or FUSE_NOT_READY.
 ******************************************************************************/
static fuse_status_t fuse_sensors_close_ctx(fuse_sensors_ctx_t* ctx)
{
  fuse_status_t status = fuse_sensors_enter(ctx);
  if(status != FUSE_OK) return status;
  fuse_sensors_close_locked(ctx);
  fuse_sensors_leave(ctx);
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Lock one active RAM slot without touching the storage bus.
 * @param  ctx Module context.
 * @param  id Application slot ID.
 * @param  slot Receives the matching descriptor.
 * @param  index Receives its table position.
 * @return FUSE_OK with the module lock held. A failure leaves no lock held.
 ******************************************************************************/
static fuse_status_t fuse_sensors_acquire(const fuse_sensors_ctx_t* ctx, fuse_id_t id, const fuse_sensor_slot_t** slot, size_t* index)
{
  if(!ctx->config) return FUSE_NOT_READY;
  *slot = fuse_sensors_find_ctx(ctx, id);
  if(!*slot) return FUSE_UNKNOWN_ID;
  *index = (size_t)(*slot - ctx->config->table);
  if(ctx->config->lock && !ctx->config->lock()) return FUSE_BUSY;
  if(ctx->open_f && ctx->active[*index]) return FUSE_OK;
  const fuse_status_t status = ctx->open_f ? FUSE_ABSENT : FUSE_NOT_READY;
  if(ctx->config->unlock) ctx->config->unlock();
  return status;
}

/*******************************************************************************
 * @brief  Save a sensor configuration and activate its slot after verification.
 * @param  ctx Module context.
 * @param  id Slot ID.
 * @param  sensor Definition bytes.
 * @param  size Exact definition size.
 * @return FUSE_OK or an argument, ID, size, lock, state or storage error.
 ******************************************************************************/
static fuse_status_t fuse_sensors_set_ctx(fuse_sensors_ctx_t* ctx, fuse_id_t id, const void* sensor, size_t size)
{
  if(!sensor) return FUSE_ARGUMENT;
  if(!ctx->config) return FUSE_NOT_READY;
  const fuse_sensor_slot_t* slot = fuse_sensors_find_ctx(ctx, id);
  if(!slot) return FUSE_UNKNOWN_ID;
  if(size != slot->size) return FUSE_SIZE;
  fuse_status_t status = fuse_sensors_enter(ctx);
  if(status != FUSE_OK) return status;

  const size_t index = (size_t)(slot - ctx->config->table);
  if(!ctx->open_f) status = FUSE_NOT_READY;
  else if(ctx->config->validate && !ctx->config->validate(id, sensor, size)) status = FUSE_RANGE;
  else if(!ctx->active[index] || memcmp(sensor, slot->sensor, size))
  {
    status = fuse_kv_write_locked(ctx->store, slot->key, sensor, size);
    if(status == FUSE_OK)
    {
      memmove(slot->sensor, sensor, size);
      fuse_sensors_reset_slot(ctx, index, true);
    }
    else if(status == FUSE_IO || status == FUSE_VERIFY || status == FUSE_NEEDS_RECOVERY)
    {
      // A failed verification cannot establish which definition survived.
      fuse_sensors_close_locked(ctx);
    }
  }
  fuse_sensors_leave(ctx);
  return status;
}

/*******************************************************************************
 * @brief  Get the saved sensor configuration from its RAM mirror.
 * @param  ctx Module context.
 * @param  id Slot ID.
 * @param  out Destination.
 * @param  size Exact definition size.
 * @return FUSE_OK, FUSE_ABSENT or an argument, ID, size, lock or state error.
 ******************************************************************************/
static fuse_status_t fuse_sensors_get_ctx(const fuse_sensors_ctx_t* ctx, fuse_id_t id, void* out, size_t size)
{
  if(!out) return FUSE_ARGUMENT;
  const fuse_sensor_slot_t* slot;
  size_t index;
  fuse_status_t status = fuse_sensors_acquire(ctx, id, &slot, &index);
  if(status != FUSE_OK) return status;
  if(size != slot->size) status = FUSE_SIZE;
  else memmove(out, slot->sensor, size);
  if(ctx->config->unlock) ctx->config->unlock();
  return status;
}

/*******************************************************************************
 * @brief  Delete the stored definition and deactivate the signal.
 * @param  ctx Module context.
 * @param  id Slot ID.
 * @return FUSE_OK, FUSE_ABSENT or an ID, lock, state or storage error.
 ******************************************************************************/
static fuse_status_t fuse_sensors_remove_ctx(fuse_sensors_ctx_t* ctx, fuse_id_t id)
{
  if(!ctx->config) return FUSE_NOT_READY;
  const fuse_sensor_slot_t* slot = fuse_sensors_find_ctx(ctx, id);
  if(!slot) return FUSE_UNKNOWN_ID;
  fuse_status_t status = fuse_sensors_enter(ctx);
  if(status != FUSE_OK) return status;

  const size_t index = (size_t)(slot - ctx->config->table);
  if(!ctx->open_f) status = FUSE_NOT_READY;
  else if(!ctx->active[index]) status = FUSE_ABSENT;
  else
  {
    status = fuse_kv_remove_locked(ctx->store, slot->key, slot->size);
    if(status == FUSE_OK || status == FUSE_ABSENT) fuse_sensors_reset_slot(ctx, index, false);
    else fuse_sensors_close_locked(ctx);
  }
  fuse_sensors_leave(ctx);
  return status;
}

/*******************************************************************************
 * @brief  Write the current measurement to RAM without accessing Flash.
 * @param  ctx Module context.
 * @param  id Slot ID.
 * @param  value Measurement bytes.
 * @param  size Exact signal size.
 * @return FUSE_OK, FUSE_ABSENT or an argument, ID, size, lock or state error.
 ******************************************************************************/
static fuse_status_t fuse_sensors_write_ctx(fuse_sensors_ctx_t* ctx, fuse_id_t id, const void* value, size_t size)
{
  if(!value) return FUSE_ARGUMENT;
  const fuse_sensor_slot_t* slot;
  size_t index;
  fuse_status_t status = fuse_sensors_acquire(ctx, id, &slot, &index);
  if(status != FUSE_OK) return status;
  if(size != slot->signal_size) status = FUSE_SIZE;
  else if(!ctx->revision[index] || memcmp(value, slot->signal, size))
  {
    memmove(slot->signal, value, size);
    if(++ctx->revision[index] == 0U) ctx->revision[index] = 1U;
  }
  if(ctx->config->unlock) ctx->config->unlock();
  return status;
}

/*******************************************************************************
 * @brief  Read the current measurement and its optional change counter from RAM.
 * @param  ctx Module context.
 * @param  id Slot ID.
 * @param  out Destination.
 * @param  size Exact signal size.
 * @param  revision Optional counter, zero until the first write.
 * @return FUSE_OK, FUSE_ABSENT or an argument, ID, size, lock or state error.
 ******************************************************************************/
static fuse_status_t fuse_sensors_read_ctx(const fuse_sensors_ctx_t* ctx, fuse_id_t id, void* out, size_t size, uint32_t* revision)
{
  if(!out) return FUSE_ARGUMENT;
  const fuse_sensor_slot_t* slot;
  size_t index;
  fuse_status_t status = fuse_sensors_acquire(ctx, id, &slot, &index);
  if(status != FUSE_OK) return status;
  if(size != slot->signal_size) status = FUSE_SIZE;
  else
  {
    memmove(out, slot->signal, size);
    if(revision) *revision = ctx->revision[index];
  }
  if(ctx->config->unlock) ctx->config->unlock();
  return status;
}


/*******************************************************************************
 * @brief  Open with diagnostics, including validation and lock failures.
 * @param  report Optional output for this attempt.
 * @return Final mount status.
 ******************************************************************************/
fuse_status_t fuse_sensors_open_report(fuse_storage_report_t* report)
{
  fuse_storage_report_t result = fuse_core_report();
  result.status = fuse_sensors_open_ctx(&sensors_s, &result);
  if(result.status != FUSE_OK) FUSE_LOGE("Sensors", "Open failed, status %d", (int)result.status);
  if(report) *report = result;
  return result.status;
}

/*******************************************************************************
 * Public API
 ******************************************************************************/
fuse_status_t fuse_sensors_init(const fuse_sensors_config_t* config) { return fuse_sensors_init_ctx(&sensors_s, config); }
fuse_status_t fuse_sensors_open(void) { return fuse_sensors_open_report(NULL); }

fuse_status_t fuse_sensors_close(void) { return fuse_sensors_close_ctx(&sensors_s); }
size_t fuse_sensors_count(void) { return fuse_sensors_count_ctx(&sensors_s); }
const fuse_sensor_slot_t* fuse_sensors_at(size_t index) { return fuse_sensors_at_ctx(&sensors_s, index); }
const fuse_sensor_slot_t* fuse_sensors_find(fuse_id_t id) { return fuse_sensors_find_ctx(&sensors_s, id); }
fuse_status_t fuse_sensors_set(fuse_id_t id, const void* sensor, size_t size) { return fuse_sensors_set_ctx(&sensors_s, id, sensor, size); }
fuse_status_t fuse_sensors_get(fuse_id_t id, void* out, size_t size) { return fuse_sensors_get_ctx(&sensors_s, id, out, size); }
fuse_status_t fuse_sensors_rem(fuse_id_t id) { return fuse_sensors_remove_ctx(&sensors_s, id); }
fuse_status_t fuse_sensors_write(fuse_id_t id, const void* value, size_t size) { return fuse_sensors_write_ctx(&sensors_s, id, value, size); }
fuse_status_t fuse_sensors_read(fuse_id_t id, void* out, size_t size, uint32_t* revision) { return fuse_sensors_read_ctx(&sensors_s, id, out, size, revision); }

#endif /* FUSE_USE_SENSORS */
