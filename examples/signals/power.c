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
#include "power.h"
#include "signals.h"
#include "fuse_signals.h"

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
FUSE_RETAINED power_signals_t power_signals;

/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Publish the supply voltage and battery charge from the power monitor.
 * @param  None.
 * @return FUSE_OK or the first signal publication error.
 ******************************************************************************/
fuse_status_t power_update(void)
{
  // Replace these two measurements with the ADC and fuel gauge readings.
  const uint16_t supply_mv = 3300U;
  const uint8_t battery_level = 85U;

  fuse_status_t status = fuse_signals_publish(SIGNAL_SUPPLY_MV, &supply_mv, sizeof supply_mv);
  if(status != FUSE_OK) return status;
  return fuse_signals_publish(SIGNAL_BATTERY, &battery_level, sizeof battery_level);
}

