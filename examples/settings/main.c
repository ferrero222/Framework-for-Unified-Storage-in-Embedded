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
#include "fuse_settings.h"
#include "settings.h"
#include "system.h"
#include "display.h"
#include <stdio.h>

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
extern const fuse_settings_config_t settings_config;

/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Load settings, update a bound field and verify the value after reopening.
 * @param  None.
 * @return Zero on success or one on failure.
 ******************************************************************************/
int main(void)
{
  if(fuse_settings_init(&settings_config) != FUSE_OK) return 1;
  if(fuse_settings_open(NULL) != FUSE_OK) return 1;

  printf("Settings: %u\n", (unsigned)fuse_settings_count());
  printf("Period: %lu ms\n", (unsigned long)system_settings.period_ms);
  printf("Brightness: %u%%\n", (unsigned)display_settings.brightness);

  // Both values are in range, but the application validators reject them.
  const uint8_t previous_retries = system_settings.retries;
  const uint8_t previous_brightness = display_settings.brightness;
  const uint8_t invalid_retries = 2U;
  const uint8_t invalid_brightness = 42U;
  if(fuse_settings_set(SETTING_SYSTEM_RETRIES, &invalid_retries, sizeof invalid_retries) != FUSE_RANGE) return 1;
  if(fuse_settings_set(SETTING_DISPLAY_BRIGHTNESS, &invalid_brightness, sizeof invalid_brightness) != FUSE_RANGE) return 1;
  if(system_settings.retries != previous_retries || display_settings.brightness != previous_brightness) return 1;
  puts("Rejected: 2 retries and 42% brightness");

  const uint8_t retries = 5U;
  if(fuse_settings_set(SETTING_SYSTEM_RETRIES, &retries, sizeof retries) != FUSE_OK) return 1;
  if(system_settings.retries != retries) return 1;
  printf("Retries: %u\n", (unsigned)system_settings.retries);

  const uint8_t brightness = 40U;
  if(fuse_settings_set(SETTING_DISPLAY_BRIGHTNESS, &brightness, sizeof brightness) != FUSE_OK) return 1;
  if(display_settings.brightness != brightness) return 1;
  printf("After set: %u%%\n", (unsigned)display_settings.brightness);

  if(settings_config.flags & FUSE_SETTINGS_PROVISIONING)
  {
    if(fuse_settings_provisioned_set(true) != FUSE_OK) return 1;
  }

  if(fuse_settings_close() != FUSE_OK) return 1;
  if(fuse_settings_open(NULL) != FUSE_OK) return 1;

  if(system_settings.retries != retries) return 1;
  uint8_t saved = 0U;
  if(fuse_settings_get(SETTING_DISPLAY_BRIGHTNESS, &saved, sizeof saved) != FUSE_OK) return 1;
  printf("After reopen: %u%%\n", (unsigned)saved);

  if(settings_config.flags & FUSE_SETTINGS_PROVISIONING)
  {
    bool provisioned = false;
    if(fuse_settings_provisioned_get(&provisioned) != FUSE_OK || !provisioned) return 1;
    puts("Provisioned: yes");
  }

  if(fuse_settings_close() != FUSE_OK) return 1;
  return saved == brightness ? 0 : 1;
}
