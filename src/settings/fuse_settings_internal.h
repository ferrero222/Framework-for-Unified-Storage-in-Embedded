/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_SETTINGS_INTERNAL_H
#define FUSE_SETTINGS_INTERNAL_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
// Private helpers shared by fuse_settings.c and fuse_validation.c.
#include "fuse_settings.h"

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
#define FUSE_SETTINGS_SCHEMA_KEY    "schema_version"
#define FUSE_SETTINGS_PROVISION_KEY "provisioned"

/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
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
 * @brief  Find a setting by its stable ID.
 * @param  config Validated table.
 * @param  id Application identifier, which may be sparse.
 * @return Dense table index or config->count if the ID is unknown.
 ******************************************************************************/
extern size_t fuse_settings_index_of(const fuse_settings_config_t* config, fuse_id_t id);

/*******************************************************************************
 * @brief  Check the stored representation and run the optional application validator.
 * @param  setting Setting descriptor.
 * @param  bytes Exactly setting->size bytes, possibly unaligned.
 * @return True if all constraints are satisfied.
 ******************************************************************************/
extern bool fuse_settings_valid(const fuse_settings_entry_t* setting, const void* bytes);

/*******************************************************************************
 * @brief  Check metadata keys, settings, initial values and consumer destinations.
 * @param  config Application settings configuration.
 * @return True if the complete configuration is valid.
 ******************************************************************************/
extern bool fuse_settings_valid_config(const fuse_settings_config_t* config);

#endif /* FUSE_SETTINGS_INTERNAL_H */
