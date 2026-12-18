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

#if FUSE_USE_SETTINGS

#include "fuse_kv_internal.h"
#include "fuse_settings_internal.h"
#include <string.h>

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
typedef struct
{
  const fuse_settings_config_t* config;
  fuse_settings_state_t state;
  fuse_kv_ctx_t* store;
  uint8_t scratch[FUSE_SETTINGS_MAX_VALUE];
} fuse_settings_ctx_t;

/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
static fuse_settings_ctx_t fuse_settings_ctx_s =
{
  .config = NULL,
  .state = FUSE_SETTINGS_CLOSED,
  .store = NULL,
  .scratch = {0}
};

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * Partition capacity and mount
 ******************************************************************************/
/*******************************************************************************
 * @brief  Budget the managed keys, alignment, sector headers and one spare GC sector.
 * @param  config Validated settings configuration.
 * @param  part FAL partition descriptor.
 * @param  sector Erase sector size in bytes.
 * @return False if the initial table cannot fit.
 ******************************************************************************/
static bool fuse_settings_fits(const fuse_settings_config_t* config, const struct fal_partition* part, size_t sector)
{
  if(sector <= FUSE_KV_RESERVE) return false;
  const size_t capacity = sector - FUSE_KV_RESERVE;
  fuse_kv_budget_t budget = { .capacity = capacity, .remaining = capacity, .used = 1 };
  for(size_t i = 0; i < config->count; ++i)
  {
    const fuse_settings_entry_t* setting = &config->table[i];
    if(!fuse_kv_budget_record(&budget, setting->key, setting->size)) return false;
  }
  if(!fuse_kv_budget_record(&budget, FUSE_SETTINGS_SCHEMA_KEY, sizeof config->version)) return false;
  if((config->flags & FUSE_SETTINGS_PROVISIONING) && !fuse_kv_budget_record(&budget, FUSE_SETTINGS_PROVISION_KEY, sizeof(uint8_t))) return false;
  // Leave at least one erase sector free for garbage collection.
  return budget.used < part->len / sector;
}

/*******************************************************************************
 * @brief  Check the settings budget before allowing the first partition write.
 * @param  ctx Settings context.
 * @param  probe True for read-only inspection.
 * @param  report Optional startup report.
 * @return FUSE_OK or the original map, size or mount error.
 ******************************************************************************/
static fuse_status_t fuse_settings_mount(fuse_settings_ctx_t* ctx, bool probe, fuse_settings_report_t* report)
{
  const struct fal_partition* part;
  size_t sector;
  fuse_status_t status = fuse_core_resolve(ctx->config->partition, &part, &sector);
  if(status != FUSE_OK) return status;
  if(!fuse_settings_fits(ctx->config, part, sector)) return FUSE_CONFIG;
  fuse_storage_report_t result = fuse_core_report();
  status = fuse_kv_open_locked(ctx->store, part, probe, (ctx->config->flags & FUSE_SETTINGS_REBUILD_CORRUPT) != 0U, &result);
  if(report)
  {
    report->created = result.created;
    report->rebuilt = result.rebuilt;
    report->recovered = result.recovered;
  }
  return status;
}

/*******************************************************************************
 * Lookup and change tracking
 ******************************************************************************/
/*******************************************************************************
 * @brief  Count the descriptors bound to this context.
 * @param  ctx Settings context.
 * @return Table length or zero before initialization.
 ******************************************************************************/
static size_t fuse_settings_count_ctx(const fuse_settings_ctx_t* ctx)
{
  if(!ctx->config) return 0;
  return ctx->config->count;
}

/*******************************************************************************
 * @brief  Look up a descriptor by table position without accessing flash.
 * @param  ctx Settings context.
 * @param  index Zero-based position in the table.
 * @return Borrowed descriptor or NULL if unconfigured or out of range.
 ******************************************************************************/
static const fuse_settings_entry_t* fuse_settings_at_ctx(const fuse_settings_ctx_t* ctx, size_t index)
{
  if(!ctx->config || index >= ctx->config->count) return NULL;
  return &ctx->config->table[index];
}

/*******************************************************************************
 * @brief  Look up a stable application ID.
 * @param  ctx Module context owned by FUSE.
 * @param  id Stable application setting ID.
 * @return Borrowed descriptor or NULL if unconfigured or unknown.
 ******************************************************************************/
static const fuse_settings_entry_t* fuse_settings_find_ctx(const fuse_settings_ctx_t* ctx, fuse_id_t id)
{
  if(!ctx->config) return NULL;
  size_t index = fuse_settings_index_of(ctx->config, id);
  return fuse_settings_at_ctx(ctx, index);
}

/*******************************************************************************
 * @brief  Record a validated table position in the change set.
 * @param  changes Bit set indexed by table position.
 * @param  i Dense index in the validated settings table.
 * @return None.
 ******************************************************************************/
static void fuse_settings_mark(fuse_settings_changes_t* changes, size_t i)
{
  changes->bits[i / FUSE_SETTINGS_WORD_BITS] |= UINT32_C(1) << (i % FUSE_SETTINGS_WORD_BITS);
}

/*******************************************************************************
 * @brief  Test a dense table position in the change set.
 * @param  changes Bit set indexed by table position.
 * @param  i Dense index in the validated settings table.
 * @return True if the corresponding bit is set.
 ******************************************************************************/
static bool fuse_settings_marked(const fuse_settings_changes_t* changes, size_t i)
{
  return (changes->bits[i / FUSE_SETTINGS_WORD_BITS] & (UINT32_C(1) << (i % FUSE_SETTINGS_WORD_BITS))) != 0;
}

/*******************************************************************************
 * @brief  Test whether a setting changed for at least one consumer.
 * @param  ctx Module context owned by FUSE.
 * @param  changes Bit set indexed by table position.
 * @param  id Stable application setting ID.
 * @return True for a marked ID, false for missing or unknown IDs.
 ******************************************************************************/
static bool fuse_settings_changed_ctx(const fuse_settings_ctx_t* ctx, const fuse_settings_changes_t* changes, fuse_id_t id)
{
  if(!ctx->config || !changes) return false;
  size_t i = fuse_settings_index_of(ctx->config, id);
  return i < ctx->config->count && fuse_settings_marked(changes, i);
}

/*******************************************************************************
 * Configuration and consumer updates
 ******************************************************************************/
/*******************************************************************************
 * @brief  Lock Settings, then acquire the optional shared storage lock.
 * @param  ctx Configured Settings context.
 * @return False if either lock is busy. No lock is held on failure.
 ******************************************************************************/
static bool fuse_settings_enter(const fuse_settings_ctx_t* ctx)
{
  if(ctx->config->lock && !ctx->config->lock()) return false;
  if(fuse_core_enter()) return true;
  if(ctx->config->unlock) ctx->config->unlock();
  return false;
}

/*******************************************************************************
 * @brief  Release the storage and Settings locks in reverse order.
 * @param  ctx Configured Settings context.
 * @return None.
 ******************************************************************************/
static void fuse_settings_leave(const fuse_settings_ctx_t* ctx)
{
  fuse_core_leave();
  if(ctx->config->unlock) ctx->config->unlock();
}

/*******************************************************************************
 * @brief  Validate and bind a static configuration without accessing flash.
 * @param  ctx Module context owned by FUSE.
 * @param  config Application configuration with static lifetime.
 * @return FUSE_OK on success, FUSE_BUSY if Settings or the selected KV is open, otherwise FUSE_CONFIG.
 * @note   Bind before concurrent access. Failure preserves the previous partition and configuration.
 ******************************************************************************/
static fuse_status_t fuse_settings_init_ctx(fuse_settings_ctx_t* ctx, const fuse_settings_config_t* config)
{
  if(ctx->state != FUSE_SETTINGS_CLOSED) return FUSE_BUSY;
  if(!fuse_settings_valid_config(config)) return FUSE_CONFIG;
  fuse_status_t status = fuse_kv_bind(config->partition, &ctx->store);
  if(status != FUSE_OK) return status;
  ctx->config = config;
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Copy a verified value to each bound field under the application lock.
 * @param  ctx Module context owned by FUSE.
 * @param  setting Setting descriptor.
 * @param  value Source bytes in the declared setting representation.
 * @return True if any consumer field changed.
 ******************************************************************************/
static bool fuse_settings_publish(const fuse_settings_ctx_t* ctx, const fuse_settings_entry_t* setting, const void* value)
{
  bool changed_f = false;
  for(size_t i = 0; i < ctx->config->consumer_count; ++i)
  {
    const fuse_settings_consumer_t* consumer = ctx->config->consumers[i];
    for(size_t j = 0; j < consumer->count; ++j)
    {
      const fuse_settings_field_t* field = &consumer->fields[j];
      if(field->id == setting->id && memcmp(field->dest, value, setting->size))
      {
        memcpy(field->dest, value, setting->size);
        changed_f = true;
      }
    }
  }
  return changed_f;
}

/*******************************************************************************
 * @brief  Consume a pending set and invoke each affected callback once.
 * @param  ctx Module context owned by FUSE.
 * @param  changes Pending changes cleared before callbacks run.
 * @return None.
 * @note   Callbacks run outside the flash lock and receive a temporary snapshot.
 ******************************************************************************/
static void fuse_settings_apply_ctx(const fuse_settings_ctx_t* ctx, fuse_settings_changes_t* changes)
{
  if(!ctx->config || !changes) return;
  fuse_settings_changes_t pending = *changes;
  memset(changes, 0, sizeof *changes);
  for(size_t i = 0; i < ctx->config->consumer_count; ++i)
  {
    const fuse_settings_consumer_t* consumer = ctx->config->consumers[i];
    if(!consumer->apply) continue;
    for(size_t j = 0; j < consumer->count; ++j)
    {
      if(fuse_settings_changed_ctx(ctx, &pending, consumer->fields[j].id))
      {
        consumer->apply(&pending);
        break;
      }
    }
  }
}

/*******************************************************************************
 * Read-only inspection
 ******************************************************************************/
/*******************************************************************************
 * @brief  Read the persisted provisioning byte.
 * @param  ctx Module context owned by FUSE.
 * @param  value Receives the raw provisioning byte.
 * @return FUSE_OK for zero or one, FUSE_INVALID for other values, or a storage error.
 ******************************************************************************/
static fuse_status_t fuse_settings_read_provision(fuse_settings_ctx_t* ctx, uint8_t* value)
{
  fuse_status_t status = fuse_kv_read_locked(ctx->store, FUSE_SETTINGS_PROVISION_KEY, value, 1);
  if(status == FUSE_OK && *value > 1) return FUSE_INVALID;
  return status;
}

/*******************************************************************************
 * @brief  Separate missing or malformed data from device and recovery errors.
 * @param  status Result of the metadata read.
 * @return True if local repair is safe to consider.
 ******************************************************************************/
static bool fuse_settings_metadata_readable(fuse_status_t status)
{
  return status == FUSE_OK || status == FUSE_ABSENT || status == FUSE_INVALID;
}

/*******************************************************************************
 * @brief  Inspect schema and provisioning without writing or publishing.
 * @param  ctx Module context owned by FUSE.
 * @param  probe Caller-owned schema and provisioning result.
 * @return FUSE_OK for readable metadata or an argument, state, mount or I/O error.
 * @note   Requires a closed store. Check compatibility separately from readability.
 ******************************************************************************/
static fuse_status_t fuse_settings_probe_ctx(fuse_settings_ctx_t* ctx, fuse_settings_probe_t* probe)
{
  if(!probe) return FUSE_ARGUMENT;
  *probe = (fuse_settings_probe_t)
  {
    .schema_status = FUSE_NOT_READY,
    .provision_status = FUSE_NOT_READY,
    .version = 0U,
    .compatible = false,
    .provisioned = false
  };
  if(!ctx->config) return FUSE_NOT_READY;
  if(!fuse_settings_enter(ctx)) return FUSE_BUSY;
  if(ctx->state != FUSE_SETTINGS_CLOSED)
  {
    fuse_settings_leave(ctx);
    return FUSE_BUSY;
  }
  fuse_status_t status = fuse_settings_mount(ctx, true, NULL);
  if(status == FUSE_OK)
  {
    probe->schema_status = fuse_kv_read_locked(ctx->store, FUSE_SETTINGS_SCHEMA_KEY, &probe->version, sizeof probe->version);
    if(!fuse_settings_metadata_readable(probe->schema_status)) status = probe->schema_status;
    probe->compatible = probe->schema_status == FUSE_OK && probe->version == ctx->config->version;
    if(status == FUSE_OK && (ctx->config->flags & FUSE_SETTINGS_PROVISIONING))
    {
      uint8_t value = 0;
      probe->provision_status = fuse_settings_read_provision(ctx, &value);
      if(!fuse_settings_metadata_readable(probe->provision_status)) status = probe->provision_status;
      probe->provisioned = probe->compatible && probe->provision_status == FUSE_OK && value == 1;
    }
  }
  fuse_kv_close_locked(ctx->store);
  fuse_settings_leave(ctx);
  return status;
}

/*******************************************************************************
 * Startup, recovery and shutdown
 ******************************************************************************/
/*******************************************************************************
 * @brief  Read and validate an exact-size setting.
 * @param  ctx Module context owned by FUSE.
 * @param  setting Setting descriptor.
 * @param  dst Destination with room for the declared value.
 * @return FUSE_OK, FUSE_INVALID, FUSE_ABSENT or the storage error.
 ******************************************************************************/
static fuse_status_t fuse_settings_read_value(fuse_settings_ctx_t* ctx, const fuse_settings_entry_t* setting, void* dst)
{
  fuse_status_t status = fuse_kv_read_locked(ctx->store, setting->key, dst, setting->size);
  if(status != FUSE_OK) return status;
  if(!fuse_settings_valid(setting, dst)) return FUSE_INVALID;
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Inspect all managed keys, repair defaults and populate consumers.
 * @param  ctx Module context owned by FUSE.
 * @param  report Startup report being populated.
 * @return FUSE_OK, FUSE_INCOMPATIBLE or the first storage error.
 * @note   Invalidate provisioning before repairs and commit the schema marker last.
 ******************************************************************************/
static fuse_status_t fuse_settings_reconcile(fuse_settings_ctx_t* ctx, fuse_settings_report_t* report)
{
  const fuse_settings_config_t* config = ctx->config;
  fuse_settings_changes_t repair = { .bits = {0} };
  uint32_t version = 0;
  // Decide whether the entire table needs factory values. Never downgrade a newer schema.
  fuse_status_t status = fuse_kv_read_locked(ctx->store, FUSE_SETTINGS_SCHEMA_KEY, &version, sizeof version);
  if(!fuse_settings_metadata_readable(status)) return status;

  FUSE_LOGD("Settings", "Schema status %d, expected version %lu", (int)status, (unsigned long)config->version);
  bool rewrite_schema = status != FUSE_OK || version != config->version;
  if(rewrite_schema && !report->created)
  {
    if(!(config->flags & FUSE_SETTINGS_RESET_OLDER_SCHEMA)) return FUSE_INCOMPATIBLE;
    if(status == FUSE_OK && version > config->version) return FUSE_INCOMPATIBLE;
  }
  // Inspect every key before changing flash. An I/O error must abort the repair.
  bool repair_needed = rewrite_schema;
  if(config->flags & FUSE_SETTINGS_PROVISIONING)
  {
    uint8_t provisioned;
    status = fuse_settings_read_provision(ctx, &provisioned);
    if(!fuse_settings_metadata_readable(status)) return status;
    if(status != FUSE_OK) repair_needed = true;
  }
  for(size_t i = 0; i < config->count; ++i)
  {
    status = fuse_settings_read_value(ctx, &config->table[i], ctx->scratch);
    if(!fuse_settings_metadata_readable(status)) return status;
    if(!rewrite_schema && status == FUSE_OK) continue;
    fuse_settings_mark(&repair, i);
    repair_needed = true;
  }
  // Clear provisioning first. Write the schema marker only after all values are verified.
  if(repair_needed && (config->flags & FUSE_SETTINGS_PROVISIONING))
  {
    const uint8_t zero = 0;
    status = fuse_kv_write_locked(ctx->store, FUSE_SETTINGS_PROVISION_KEY, &zero, sizeof zero);
    if(status != FUSE_OK) return status;
    if(!report->created) FUSE_LOGW("Settings", "Provisioning reset");
  }
  for(size_t i = 0; i < config->count; ++i)
  {
    if(!fuse_settings_marked(&repair, i)) continue;
    const fuse_settings_entry_t* setting = &config->table[i];
    status = fuse_kv_write_locked(ctx->store, setting->key, setting->initial, setting->size);
    if(status != FUSE_OK) return status;
    if(!report->created) FUSE_LOGW("Settings", "Restored default for '%s'", setting->key);
    ++report->restored;
  }
  if(rewrite_schema)
  {
    status = fuse_kv_write_locked(ctx->store, FUSE_SETTINGS_SCHEMA_KEY, &config->version, sizeof config->version);
    if(status != FUSE_OK) return status;
    report->schema_written = true;
    FUSE_LOGI("Settings", "Stored schema version %lu", (unsigned long)config->version);
  }
  report->repaired = repair_needed;
  if(repair_needed && !report->created) report->recovered = true;
  // Publish only verified values to RAM, without calling application callbacks at startup.
  for(size_t i = 0; i < config->count; ++i)
  {
    const fuse_settings_entry_t* setting = &config->table[i];
    status = fuse_settings_read_value(ctx, setting, ctx->scratch);
    if(status != FUSE_OK) return status;
    fuse_settings_publish(ctx, setting, ctx->scratch);
  }
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Open storage and initialize consumers without invoking callbacks.
 * @param  ctx Module context owned by FUSE.
 * @param  report Optional startup result and repair counters.
 * @return FUSE_OK when ready or the original configuration, state or storage error.
 * @note   Close before retrying. The report distinguishes RAM fallback from failure.
 ******************************************************************************/
static fuse_status_t fuse_settings_open_ctx(fuse_settings_ctx_t* ctx, fuse_settings_report_t* report)
{
  if(!ctx->config) return FUSE_NOT_READY;
  if(!fuse_settings_enter(ctx)) return FUSE_BUSY;
  if(ctx->state != FUSE_SETTINGS_CLOSED)
  {
    fuse_settings_leave(ctx);
    return FUSE_BUSY;
  }
  fuse_settings_report_t result =
  {
    .state = FUSE_SETTINGS_CLOSED,
    .status = FUSE_NOT_READY,
    .created = false,
    .rebuilt = false,
    .schema_written = false,
    .repaired = false,
    .restored = 0U,
    .recovered = false
  };
  result.status = fuse_settings_mount(ctx, false, &result);
  if(result.status == FUSE_OK) result.status = fuse_settings_reconcile(ctx, &result);
  if(result.status == FUSE_OK) ctx->state = FUSE_SETTINGS_READY;
  else
  {
    fuse_kv_close_locked(ctx->store);
    ctx->state = (ctx->config->flags & FUSE_SETTINGS_FALLBACK) ? FUSE_SETTINGS_DEFAULTS_ONLY : FUSE_SETTINGS_FAILED;
    /* Never leave consumers with a partial mixture after a failed load. */
    for(size_t i = 0; i < ctx->config->count; ++i)
    {
      const fuse_settings_entry_t* setting = &ctx->config->table[i];
      fuse_settings_publish(ctx, setting, setting->initial);
    }
  }
  if(result.status == FUSE_OK)
  {
    FUSE_LOGI("Settings", "Loaded %u settings, schema %lu", (unsigned)ctx->config->count, (unsigned long)ctx->config->version);
  }
  else
  {
    FUSE_LOGE("Settings", "Open failed, status %d", (int)result.status);
    if(ctx->state == FUSE_SETTINGS_DEFAULTS_ONLY) FUSE_LOGW("Settings", "Using RAM defaults");
  }
  result.state = ctx->state;
  if(report) *report = result;
  fuse_settings_leave(ctx);
  return result.status;
}

/*******************************************************************************
 * @brief  Close storage while retaining the application configuration.
 * @param  ctx Module context owned by FUSE.
 * @return FUSE_OK, FUSE_NOT_READY if unconfigured or FUSE_BUSY if the lock failed.
 ******************************************************************************/
static fuse_status_t fuse_settings_close_ctx(fuse_settings_ctx_t* ctx)
{
  if(!ctx->config) return FUSE_NOT_READY;
  if(!fuse_settings_enter(ctx)) return FUSE_BUSY;
  fuse_kv_close_locked(ctx->store);
  ctx->state = FUSE_SETTINGS_CLOSED;
  fuse_settings_leave(ctx);
  return FUSE_OK;
}

/*******************************************************************************
 * Read and publish settings
 ******************************************************************************/
/*******************************************************************************
 * @brief  Copy a verified setting or a RAM fallback while holding the lock.
 * @param  ctx Module context owned by FUSE.
 * @param  setting Setting descriptor.
 * @param  out Caller-owned result buffer.
 * @return FUSE_OK, FUSE_DEFAULTED, FUSE_NOT_READY or the storage error.
 ******************************************************************************/
static fuse_status_t fuse_settings_get_locked(fuse_settings_ctx_t* ctx, const fuse_settings_entry_t* setting, void* out)
{
  if(ctx->state == FUSE_SETTINGS_DEFAULTS_ONLY)
  {
    memcpy(out, setting->initial, setting->size);
    return FUSE_DEFAULTED;
  }
  if(ctx->state != FUSE_SETTINGS_READY) return FUSE_NOT_READY;
  fuse_status_t status = fuse_settings_read_value(ctx, setting, ctx->scratch);
  if(status == FUSE_OK) memcpy(out, ctx->scratch, setting->size);
  return status;
}

/*******************************************************************************
 * @brief  Copy one externally readable setting.
 * @param  ctx Module context owned by FUSE.
 * @param  id Stable application setting ID.
 * @param  out Caller-owned result buffer.
 * @param  capacity Available destination bytes.
 * @return FUSE_OK or FUSE_DEFAULTED with data, otherwise an argument, access, state or storage error.
 ******************************************************************************/
static fuse_status_t fuse_settings_get_ctx(fuse_settings_ctx_t* ctx, fuse_id_t id, void* out, size_t capacity)
{
  if(!ctx->config) return FUSE_NOT_READY;
  if(!out) return FUSE_ARGUMENT;
  const fuse_settings_entry_t* setting = fuse_settings_find_ctx(ctx, id);
  if(!setting) return FUSE_UNKNOWN_ID;
  if(!(setting->access & FUSE_RO)) return FUSE_ACCESS;
  if(capacity < setting->size) return FUSE_SIZE;
  if(!fuse_settings_enter(ctx)) return FUSE_BUSY;
  fuse_settings_changes_t changes = { .bits = {0U} };
  fuse_status_t status = fuse_settings_get_locked(ctx, setting, out);
  if((status == FUSE_INVALID || status == FUSE_ABSENT) && (ctx->config->flags & FUSE_SETTINGS_REPAIR_ON_READ))
  {
    status = FUSE_OK;
    if(ctx->config->flags & FUSE_SETTINGS_PROVISIONING)
    {
      const uint8_t zero = 0U;
      status = fuse_kv_write_locked(ctx->store, FUSE_SETTINGS_PROVISION_KEY, &zero, sizeof zero);
    }
    if(status == FUSE_OK) status = fuse_kv_write_locked(ctx->store, setting->key, setting->initial, setting->size);
    if(status == FUSE_OK)
    {
      if(fuse_settings_publish(ctx, setting, setting->initial)) fuse_settings_mark(&changes, (size_t)(setting - ctx->config->table));
      FUSE_LOGW("Settings", "Restored default for '%s' on read", setting->key);
      memmove(out, setting->initial, setting->size);
      status = FUSE_DEFAULTED;
    }
  }
  fuse_settings_leave(ctx);
  if(status == FUSE_DEFAULTED) fuse_settings_apply_ctx(ctx, &changes);
  return status;
}

/*******************************************************************************
 * @brief  Reload one registered consumer without calling its apply handler.
 * @param  ctx Module context owned by FUSE.
 * @param  consumer Registered consumer descriptor.
 * @return FUSE_OK or FUSE_DEFAULTED on success, otherwise an argument, state or read error.
 * @note   Earlier fields may already be loaded if a later read fails.
 ******************************************************************************/
static fuse_status_t fuse_settings_load_ctx(fuse_settings_ctx_t* ctx, const fuse_settings_consumer_t* consumer)
{
  if(!ctx->config) return FUSE_NOT_READY;
  if(!consumer) return FUSE_ARGUMENT;
  size_t i = 0;
  while(i < ctx->config->consumer_count && ctx->config->consumers[i] != consumer) ++i;
  if(i == ctx->config->consumer_count) return FUSE_ARGUMENT;
  if(!fuse_settings_enter(ctx)) return FUSE_BUSY;
  fuse_status_t status = FUSE_OK;
  for(size_t j = 0; j < consumer->count; ++j)
  {
    const fuse_settings_field_t* field = &consumer->fields[j];
    const fuse_settings_entry_t* setting = fuse_settings_find_ctx(ctx, field->id);
    status = fuse_settings_get_locked(ctx, setting, field->dest);
    if(status != FUSE_OK && status != FUSE_DEFAULTED) break;
  }
  fuse_settings_leave(ctx);
  return status;
}

/*******************************************************************************
 * Validate and commit changes
 ******************************************************************************/
/*******************************************************************************
 * @brief  Validate every request before committing the first value.
 * @param  ctx Module context owned by FUSE.
 * @param  writes Immutable array of setting writes.
 * @param  count Number of entries in the request.
 * @return FUSE_OK or an ID, duplicate, access, size, argument or range error.
 ******************************************************************************/
static fuse_status_t fuse_settings_check_writes(const fuse_settings_ctx_t* ctx, const fuse_settings_write_t* writes, size_t count)
{
  fuse_settings_changes_t seen = { .bits = {0} };
  for(size_t i = 0; i < count; ++i)
  {
    const fuse_settings_write_t* write = &writes[i];
    size_t index = fuse_settings_index_of(ctx->config, write->id);
    if(index == ctx->config->count) return FUSE_UNKNOWN_ID;
    if(fuse_settings_marked(&seen, index)) return FUSE_DUPLICATE;
    fuse_settings_mark(&seen, index);
    const fuse_settings_entry_t* setting = &ctx->config->table[index];
    if(!write->data) return FUSE_ARGUMENT;
    if(!(setting->access & FUSE_WO)) return FUSE_ACCESS;
    if(write->size != setting->size) return FUSE_SIZE;
    if(!fuse_settings_valid(setting, write->data)) return FUSE_RANGE;
  }
  return FUSE_OK;
}

/*******************************************************************************
 * @brief  Validate a batch and commit each value in order.
 * @param  ctx Module context owned by FUSE.
 * @param  writes Immutable array of setting writes.
 * @param  count Number of entries in the request.
 * @param  completed Optional count of the verified prefix, including unchanged entries.
 * @param  deferred Optional zero-initialized accumulator for delayed callbacks.
 * @return FUSE_OK on full success or the first validation, state or storage error.
 * @note   A failure leaves the verified prefix committed. Apply deferred changes even on error.
 ******************************************************************************/
static fuse_status_t fuse_settings_set_many_ctx(fuse_settings_ctx_t* ctx, const fuse_settings_write_t* writes, size_t count, size_t* completed, fuse_settings_changes_t* deferred)
{
  if(completed) *completed = 0;
  if(!ctx->config) return FUSE_NOT_READY;
  if(!writes || !count || count > ctx->config->count) return FUSE_ARGUMENT;
  if(!fuse_settings_enter(ctx)) return FUSE_BUSY;
  fuse_settings_changes_t changes = { .bits = {0} };
  fuse_status_t status = FUSE_NOT_READY;
  if(ctx->state == FUSE_SETTINGS_READY) status = fuse_settings_check_writes(ctx, writes, count);
  // Each successful write updates its consumers. A later error leaves this prefix committed.
  for(size_t i = 0; status == FUSE_OK && i < count; ++i)
  {
    size_t index = fuse_settings_index_of(ctx->config, writes[i].id);
    const fuse_settings_entry_t* setting = &ctx->config->table[index];
    status = fuse_kv_write_locked(ctx->store, setting->key, writes[i].data, setting->size);
    if(status != FUSE_OK) break;
    if(fuse_settings_publish(ctx, setting, writes[i].data)) fuse_settings_mark(&changes, index);
    if(completed) *completed = i + 1;
  }
  fuse_settings_leave(ctx);
  if(deferred)
  {
    const size_t words = sizeof changes.bits / sizeof changes.bits[0];
    for(size_t i = 0; i < words; ++i) deferred->bits[i] |= changes.bits[i];
  }
  else fuse_settings_apply_ctx(ctx, &changes);
  return status;
}

/*******************************************************************************
 * @brief  Validate and persist a setting before publishing the verified bytes.
 * @param  ctx Module context owned by FUSE.
 * @param  id Stable application setting ID.
 * @param  value Source bytes in the declared setting representation.
 * @param  size Exact byte count.
 * @return FUSE_OK on success, including identical values, or a validation, state or storage error.
 ******************************************************************************/
static fuse_status_t fuse_settings_set_ctx(fuse_settings_ctx_t* ctx, fuse_id_t id, const void* value, size_t size)
{
  const fuse_settings_write_t write = { .id = id, .data = value, .size = size };
  return fuse_settings_set_many_ctx(ctx, &write, 1, NULL, NULL);
}

/*******************************************************************************
 * @brief  Clear provisioning and restore all managed defaults, including RO and WO.
 * @param  ctx Module context owned by FUSE.
 * @return FUSE_OK on success or the first state or storage error.
 * @note   Only managed keys are replaced. Earlier writes survive a later failure.
 ******************************************************************************/
static fuse_status_t fuse_settings_restore_defaults_ctx(fuse_settings_ctx_t* ctx)
{
  if(!ctx->config) return FUSE_NOT_READY;
  if(!fuse_settings_enter(ctx)) return FUSE_BUSY;
  fuse_settings_changes_t changes = { .bits = {0} };
  fuse_status_t status = ctx->state == FUSE_SETTINGS_READY ? FUSE_OK : FUSE_NOT_READY;
  if(status == FUSE_OK && (ctx->config->flags & FUSE_SETTINGS_PROVISIONING))
  {
    const uint8_t zero = 0;
    status = fuse_kv_write_locked(ctx->store, FUSE_SETTINGS_PROVISION_KEY, &zero, 1);
  }
  for(size_t i = 0; status == FUSE_OK && i < ctx->config->count; ++i)
  {
    const fuse_settings_entry_t* setting = &ctx->config->table[i];
    status = fuse_kv_write_locked(ctx->store, setting->key, setting->initial, setting->size);
    if(status == FUSE_OK && fuse_settings_publish(ctx, setting, setting->initial)) fuse_settings_mark(&changes, i);
  }
  fuse_settings_leave(ctx);
  fuse_settings_apply_ctx(ctx, &changes);
  return status;
}

/*******************************************************************************
 * Provisioning
 ******************************************************************************/
/*******************************************************************************
 * @brief  Read the optional provisioning flag.
 * @param  ctx Module context owned by FUSE.
 * @param  out Receives the flag, cleared on failure.
 * @return FUSE_OK on success, FUSE_CONFIG if disabled or an argument, state or storage error.
 ******************************************************************************/
static fuse_status_t fuse_settings_provisioned_get_ctx(fuse_settings_ctx_t* ctx, bool* out)
{
  if(!out) return FUSE_ARGUMENT;
  *out = false;
  if(!ctx->config) return FUSE_NOT_READY;
  if(!(ctx->config->flags & FUSE_SETTINGS_PROVISIONING)) return FUSE_CONFIG;
  if(!fuse_settings_enter(ctx)) return FUSE_BUSY;
  uint8_t value = 0;
  fuse_status_t status = FUSE_NOT_READY;
  if(ctx->state == FUSE_SETTINGS_READY) status = fuse_settings_read_provision(ctx, &value);
  if(status == FUSE_OK) *out = value == 1;
  fuse_settings_leave(ctx);
  return status;
}

/*******************************************************************************
 * @brief  Store and verify the provisioning flag.
 * @param  ctx Module context owned by FUSE.
 * @param  value True when application provisioning is complete.
 * @return FUSE_OK on success, FUSE_CONFIG if disabled or a state or storage error.
 ******************************************************************************/
static fuse_status_t fuse_settings_provisioned_set_ctx(fuse_settings_ctx_t* ctx, bool value)
{
  if(!ctx->config) return FUSE_NOT_READY;
  if(!(ctx->config->flags & FUSE_SETTINGS_PROVISIONING)) return FUSE_CONFIG;
  if(!fuse_settings_enter(ctx)) return FUSE_BUSY;
  const uint8_t flag = value ? 1U : 0U;
  fuse_status_t status = FUSE_NOT_READY;
  if(ctx->state == FUSE_SETTINGS_READY) status = fuse_kv_write_locked(ctx->store, FUSE_SETTINGS_PROVISION_KEY, &flag, sizeof flag);
  fuse_settings_leave(ctx);
  return status;
}

/*******************************************************************************
 * Context wrappers
 ******************************************************************************/
size_t fuse_settings_count(void) { return fuse_settings_count_ctx(&fuse_settings_ctx_s); }
const fuse_settings_entry_t* fuse_settings_at(size_t index) { return fuse_settings_at_ctx(&fuse_settings_ctx_s, index); }
const fuse_settings_entry_t* fuse_settings_find(fuse_id_t id) { return fuse_settings_find_ctx(&fuse_settings_ctx_s, id); }
bool fuse_changed(const fuse_settings_changes_t* changes, fuse_id_t id) { return fuse_settings_changed_ctx(&fuse_settings_ctx_s, changes, id); }
fuse_status_t fuse_settings_init(const fuse_settings_config_t* config) { return fuse_settings_init_ctx(&fuse_settings_ctx_s, config); }
void fuse_settings_apply(fuse_settings_changes_t* changes) { fuse_settings_apply_ctx(&fuse_settings_ctx_s, changes); }
fuse_status_t fuse_settings_probe(fuse_settings_probe_t* probe) { return fuse_settings_probe_ctx(&fuse_settings_ctx_s, probe); }
fuse_status_t fuse_settings_open(fuse_settings_report_t* report) { return fuse_settings_open_ctx(&fuse_settings_ctx_s, report); }
fuse_status_t fuse_settings_close(void) { return fuse_settings_close_ctx(&fuse_settings_ctx_s); }
fuse_status_t fuse_settings_get(fuse_id_t id, void* out, size_t capacity) { return fuse_settings_get_ctx(&fuse_settings_ctx_s, id, out, capacity); }
fuse_status_t fuse_settings_load(const fuse_settings_consumer_t* consumer) { return fuse_settings_load_ctx(&fuse_settings_ctx_s, consumer); }
fuse_status_t fuse_settings_set_many(const fuse_settings_write_t* writes, size_t count, size_t* completed, fuse_settings_changes_t* deferred) { return fuse_settings_set_many_ctx(&fuse_settings_ctx_s, writes, count, completed, deferred); }
fuse_status_t fuse_settings_set(fuse_id_t id, const void* value, size_t size) { return fuse_settings_set_ctx(&fuse_settings_ctx_s, id, value, size); }
fuse_status_t fuse_settings_restore_defaults(void) { return fuse_settings_restore_defaults_ctx(&fuse_settings_ctx_s); }
fuse_status_t fuse_settings_provisioned_get(bool* out) { return fuse_settings_provisioned_get_ctx(&fuse_settings_ctx_s, out); }
fuse_status_t fuse_settings_provisioned_set(bool value) { return fuse_settings_provisioned_set_ctx(&fuse_settings_ctx_s, value); }

#endif /* FUSE_USE_SETTINGS */
