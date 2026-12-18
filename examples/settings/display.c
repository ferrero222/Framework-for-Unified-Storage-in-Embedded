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
#include "display.h"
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
display_settings_t display_settings =
{
  .enabled     = 0U,
  .brightness  = 0U,
  .contrast    = 0U,
  .inverted    = 0U,
  .sleep_s     = 0U
};

/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
/*******************************************************************************
 * Display settings bindings
 ******************************************************************************/
FUSE_TABLE(static const fuse_settings_field_t, display_fields,
  /*---------[ID]---------------------[Destination]-----------------------[Size]----------------*/
  { SETTING_DISPLAY_ENABLED,    &display_settings.enabled,    sizeof display_settings.enabled    },
  { SETTING_DISPLAY_BRIGHTNESS, &display_settings.brightness, sizeof display_settings.brightness },
  { SETTING_DISPLAY_CONTRAST,   &display_settings.contrast,   sizeof display_settings.contrast   },
  { SETTING_DISPLAY_INVERTED,   &display_settings.inverted,   sizeof display_settings.inverted   },
  { SETTING_DISPLAY_SLEEP_S,    &display_settings.sleep_s,    sizeof display_settings.sleep_s    }
  /*---------------------------------------------------------------------------------------------*/
);

const fuse_settings_consumer_t display_consumer = { .fields = display_fields, .count  = display_fields_count, .apply  = NULL };

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
