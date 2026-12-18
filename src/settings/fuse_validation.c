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
#include "fuse_cfg.h"

#if FUSE_USE_SETTINGS

#include "fuse_settings_internal.h"
#include "fuse_kv_internal.h"
#include <float.h>
#include <string.h>

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Check the declared bounds and the actual integer value.
 * @param  setting Descriptor with signed 64-bit limits.
 * @param  value Decoded native integer.
 * @param  minimum Smallest value supported by the type.
 * @param  maximum Largest value supported by the type.
 * @return True if both bounds and the value fit.
 ******************************************************************************/
static bool fuse_integer_valid(const fuse_settings_entry_t* setting, int64_t value, int64_t minimum, int64_t maximum)
{
  if(setting->range.integer.min < minimum) return false;
  if(setting->range.integer.max > maximum) return false;
  if(value < setting->range.integer.min) return false;
  if(value > setting->range.integer.max) return false;
  return true;
}

/*******************************************************************************
 * @brief  Decode one value without assuming aligned storage.
 * @param  setting Descriptor containing type, size and allowed range.
 * @param  bytes Native value representation.
 * @return True when the built-in type checks pass.
 ******************************************************************************/
static bool fuse_type_valid(const fuse_settings_entry_t* setting, const void* bytes)
{
  switch(setting->type)
  {
      case FUSE_TYPE_BOOL: {
          uint8_t value;
          if(setting->size != sizeof value) return false;
          memcpy(&value, bytes, sizeof value);
          return fuse_integer_valid(setting, value, 0, 1); 
    } case FUSE_TYPE_U8: {
           uint8_t value;
           if(setting->size != sizeof value) return false;
           memcpy(&value, bytes, sizeof value);
           return fuse_integer_valid(setting, value, 0, UINT8_MAX);
    } case FUSE_TYPE_U16: {
           uint16_t value;
           if(setting->size != sizeof value) return false;
           memcpy(&value, bytes, sizeof value);
           return fuse_integer_valid(setting, value, 0, UINT16_MAX);
    } case FUSE_TYPE_U32: {
           uint32_t value;
           if(setting->size != sizeof value) return false;
           memcpy(&value, bytes, sizeof value);
           return fuse_integer_valid(setting, value, 0, UINT32_MAX);
    } case FUSE_TYPE_I8: {
           int8_t value;
           if(setting->size != sizeof value) return false;
           memcpy(&value, bytes, sizeof value);
           return fuse_integer_valid(setting, value, INT8_MIN, INT8_MAX);
    } case FUSE_TYPE_I16: {
           int16_t value;
           if(setting->size != sizeof value) return false;
           memcpy(&value, bytes, sizeof value);
           return fuse_integer_valid(setting, value, INT16_MIN, INT16_MAX);
    } case FUSE_TYPE_I32: {
           int32_t value;
           if(setting->size != sizeof value) return false;
           memcpy(&value, bytes, sizeof value);
           return fuse_integer_valid(setting, value, INT32_MIN, INT32_MAX);
    } case FUSE_TYPE_FLOAT: {
           float value;
           if(setting->size != sizeof value) return false;
           memcpy(&value, bytes, sizeof value);
           return setting->range.real.min >= -FLT_MAX && setting->range.real.max <= FLT_MAX && value >= setting->range.real.min && value <= setting->range.real.max;
    } case FUSE_TYPE_STRING: {
           return memchr(bytes, 0, setting->size) != NULL;
    } case FUSE_TYPE_BLOB: {
          return true;
    } default:
          return setting->type >= FUSE_TYPE_USER && setting->validate != NULL;
  }
}

/*******************************************************************************
 * @brief  Reject duplicate IDs, duplicate keys and collisions with service keys.
 * @param  config Application settings configuration.
 * @param  index Current row, all earlier rows already checked.
 * @return True if the descriptor and its factory value can be used.
 ******************************************************************************/
static bool fuse_descriptor_valid(const fuse_settings_config_t* config, size_t index)
{
  const fuse_settings_entry_t* setting = &config->table[index];
  if(!fuse_kv_key_valid(setting->key)) return false;
  if(setting->access < FUSE_RO || setting->access > FUSE_RW) return false;
  if(!strcmp(setting->key, FUSE_SETTINGS_SCHEMA_KEY)) return false;
  if(!strcmp(setting->key, FUSE_SETTINGS_PROVISION_KEY)) return false;
  if(!fuse_settings_valid(setting, setting->initial)) return false;
  for(size_t i = 0; i < index; ++i)
  {
    const fuse_settings_entry_t* previous = &config->table[i];
    if(previous->id == setting->id || !strcmp(previous->key, setting->key)) return false;
  }
  return true;
}

/*******************************************************************************
 * @brief  Check a consumer and the exact size of every destination.
 * @param  config Application settings configuration.
 * @param  index Position of the consumer in the registry.
 * @return True if the consumer can receive its settings safely.
 ******************************************************************************/
static bool fuse_consumer_valid(const fuse_settings_config_t* config, size_t index)
{
  const fuse_settings_consumer_t* consumer = config->consumers[index];
  if(!consumer || !consumer->fields || !consumer->count) return false;
  for(size_t i = 0; i < index; ++i)
  {
    if(config->consumers[i] == consumer) return false;
  }
  for(size_t i = 0; i < consumer->count; ++i)
  {
    const fuse_settings_field_t* field = &consumer->fields[i];
    size_t position = fuse_settings_index_of(config, field->id);
    if(position == config->count || !field->dest) return false;
    if(field->size != config->table[position].size) return false;
  }
  return true;
}

/*******************************************************************************
 * @brief  Find a setting by its stable ID.
 * @param  config Validated table.
 * @param  id Application identifier, which may be sparse.
 * @return Dense table index or config->count if the ID is unknown.
 ******************************************************************************/
size_t fuse_settings_index_of(const fuse_settings_config_t* config, fuse_id_t id)
{
  for(size_t i = 0; i < config->count; ++i)
  {
    if(config->table[i].id == id) return i;
  }
  return config->count;
}

/*******************************************************************************
 * @brief  Check the stored representation and run the optional application validator.
 * @param  setting Setting descriptor.
 * @param  bytes Exactly setting->size bytes, possibly unaligned.
 * @return True if all constraints are satisfied.
 ******************************************************************************/
bool fuse_settings_valid(const fuse_settings_entry_t* setting, const void* bytes)
{
  if(!setting || !bytes || !setting->size || setting->size > FUSE_SETTINGS_MAX_VALUE) return false;
  if(!fuse_type_valid(setting, bytes)) return false;
  if(!setting->validate) return true;
  return setting->validate(bytes, setting->size, setting->user);
}

/*******************************************************************************
 * @brief  Check metadata keys, settings, initial values and consumer destinations.
 * @param  config Application settings configuration.
 * @return True if the complete configuration is valid.
 ******************************************************************************/
bool fuse_settings_valid_config(const fuse_settings_config_t* config)
{
  if(!config || !config->table || !config->count || config->count > FUSE_SETTINGS_MAX_COUNT) return false;
  if(config->consumer_count && !config->consumers) return false;
  if((config->lock == NULL) != (config->unlock == NULL)) return false;
  if(!fuse_kv_key_valid(FUSE_SETTINGS_SCHEMA_KEY) || !fuse_kv_key_valid(FUSE_SETTINGS_PROVISION_KEY)) return false;
  const uint32_t supported = FUSE_SETTINGS_PROVISIONING | FUSE_SETTINGS_RESET_OLDER_SCHEMA |
                             FUSE_SETTINGS_REBUILD_CORRUPT | FUSE_SETTINGS_FALLBACK | FUSE_SETTINGS_REPAIR_ON_READ;
  if(config->flags & ~supported) return false;
  for(size_t i = 0; i < config->count; ++i)
  {
    if(!fuse_descriptor_valid(config, i)) return false;
  }
  for(size_t i = 0; i < config->consumer_count; ++i)
  {
    if(!fuse_consumer_valid(config, i)) return false;
  }
  return true;
}

#endif /* FUSE_USE_SETTINGS */
