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
#include "signals.h"
#include "fuse_signals.h"
#include "power.h"
#include "led.h"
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
extern const fuse_signals_config_t signals_config;

/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Publish power readings, control the LED and demonstrate retained RAM.
 * @param  None.
 * @return Zero on success or one on failure.
 ******************************************************************************/
int main(void)
{
  if(fuse_signals_init(&signals_config) != FUSE_OK) return 1;
  if(power_update() != FUSE_OK) return 1;

  uint16_t voltage = 0U;
  uint8_t battery = 0U;
  if(fuse_signals_get(SIGNAL_SUPPLY_MV, &voltage, sizeof voltage) != FUSE_OK) return 1;
  if(fuse_signals_get(SIGNAL_BATTERY, &battery, sizeof battery) != FUSE_OK) return 1;
  printf("Supply: %u mV, battery: %u%%\n", (unsigned)voltage, (unsigned)battery);

  const uint8_t enabled = 1U;
  if(fuse_signals_set(SIGNAL_LED_ON, &enabled, sizeof enabled) != FUSE_OK) return 1;
  if(led_update() != FUSE_OK) return 1;

  // Anonymous signals are accessed by ID without importing an owner module.
  const uint16_t session_id = 42U;
  if(fuse_signals_set(SIGNAL_SERVICE_MODE, &enabled, sizeof enabled) != FUSE_OK) return 1;
  if(fuse_signals_set(SIGNAL_SESSION_ID, &session_id, sizeof session_id) != FUSE_OK) return 1;

  // Simulate a second startup without publishing any new values.
  if(fuse_signals_init(&signals_config) != FUSE_OK) return 1;
  if(fuse_signals_get(SIGNAL_SUPPLY_MV, &voltage, sizeof voltage) != FUSE_OK) return 1;
  uint8_t service = 0U;
  uint16_t session = 0U;
  if(fuse_signals_get(SIGNAL_SERVICE_MODE, &service, sizeof service) != FUSE_OK) return 1;
  if(fuse_signals_get(SIGNAL_SESSION_ID, &session, sizeof session) != FUSE_OK) return 1;
  printf("After init: %u mV, service: %s, session: %u\n", (unsigned)voltage, service ? "on" : "off", (unsigned)session);

  if(fuse_signals_restore_defaults() != FUSE_OK) return 1;
  if(fuse_signals_get(SIGNAL_SUPPLY_MV, &voltage, sizeof voltage) != FUSE_OK) return 1;
  printf("After reset: %u mV\n", (unsigned)voltage);
  return led_update() == FUSE_OK ? 0 : 1;
}

