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
#include "system.h"
#include "settings.h"

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
system_settings_t system_settings =
{
  .enabled     = 0U,
  .period_ms   = 0U,
  .timeout_ms  = 0U,
  .retries     = 0U,
  .offset      = 0U
};

/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
/*******************************************************************************
 * System settings bindings
 ******************************************************************************/
FUSE_TABLE(static const fuse_settings_field_t, system_fields,
  /*---------[ID]------------------[Destination]-----------------------[Size]----------------*/
  { SETTING_SYSTEM_ENABLED,    &system_settings.enabled,    sizeof system_settings.enabled    },
  { SETTING_SYSTEM_PERIOD_MS,  &system_settings.period_ms,  sizeof system_settings.period_ms  },
  { SETTING_SYSTEM_TIMEOUT_MS, &system_settings.timeout_ms, sizeof system_settings.timeout_ms },
  { SETTING_SYSTEM_RETRIES,    &system_settings.retries,    sizeof system_settings.retries    },
  { SETTING_SYSTEM_OFFSET,     &system_settings.offset,     sizeof system_settings.offset     }
  /*------------------------------------------------------------------------------------------*/
);

const fuse_settings_consumer_t system_consumer = { .fields = system_fields, .count  = system_fields_count, .apply  = NULL };

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
