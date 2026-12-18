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
#include "led.h"
#include "signals.h"
#include "fuse_signals.h"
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
FUSE_RETAINED led_signals_t led_signals;

/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Read the current LED command and apply it to the indicator.
 * @param  None.
 * @return FUSE_OK or the first signal read error.
 ******************************************************************************/
fuse_status_t led_update(void)
{
  uint8_t on = 0U;
  uint16_t blink_ms = 0U;
  fuse_status_t status = fuse_signals_get(SIGNAL_LED_ON, &on, sizeof on);
  if(status != FUSE_OK) return status;
  status = fuse_signals_get(SIGNAL_BLINK_MS, &blink_ms, sizeof blink_ms);
  if(status != FUSE_OK) return status;

  // On the board, update the LED output and its timer here.
  printf("LED: %s, period: %u ms\n", on ? "on" : "off", (unsigned)blink_ms);
  return FUSE_OK;
}

