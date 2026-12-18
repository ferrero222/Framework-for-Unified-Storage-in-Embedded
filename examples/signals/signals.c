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
 * Anonymous signals
 ******************************************************************************/
// These signals have no separate owner. Only this file needs their storage.
typedef struct
{
  uint8_t service_mode;
  uint16_t session_id;
} anonymous_signals_t;

static FUSE_RETAINED anonymous_signals_t anonymous_signals;

/*******************************************************************************
 * Local function prototypes
 ******************************************************************************/
static bool signals_lock(void);
static void signals_unlock(void);

/*******************************************************************************
 * Signals table
 ******************************************************************************/
FUSE_TABLE(static const fuse_signal_t, signals,
  /*[ID]-----------------[NAME]-----------[TYPE]----------[ACCESS]-[SIZE]---------------------------------[VALUE]-------------------------[DEFAULT]---------------*/
  { SIGNAL_SUPPLY_MV,    "supply_mv",     FUSE_TYPE_U16,  FUSE_RO, sizeof power_signals.supply_mv,        &power_signals.supply_mv,        NULL                    },
  { SIGNAL_BATTERY,      "battery_level", FUSE_TYPE_U8,   FUSE_RO, sizeof power_signals.battery_level,    &power_signals.battery_level,    NULL                    },
  { SIGNAL_LED_ON,       "led_on",        FUSE_TYPE_BOOL, FUSE_RW, sizeof led_signals.on,                 &led_signals.on,                 NULL                    },
  { SIGNAL_BLINK_MS,     "blink_ms",      FUSE_TYPE_U16,  FUSE_RW, sizeof led_signals.blink_ms,           &led_signals.blink_ms,           &(const uint16_t){500U} },
  { SIGNAL_SERVICE_MODE, "service_mode",  FUSE_TYPE_BOOL, FUSE_RW, sizeof anonymous_signals.service_mode, &anonymous_signals.service_mode, NULL                    },
  { SIGNAL_SESSION_ID,   "session_id",    FUSE_TYPE_U16,  FUSE_RW, sizeof anonymous_signals.session_id,   &anonymous_signals.session_id,   NULL                    }
  /*--------------------------------------------------------------------------------------------------------------------------------------------------------------*/
);

/*******************************************************************************
 * Signals configuration
 ******************************************************************************/
const fuse_signals_config_t signals_config =
{
  .table  = signals,
  .count  = signals_count,
  .flags  = FUSE_SIGNALS_CHECK_MAGIC,
  .lock   = signals_lock,
  .unlock = signals_unlock
};

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Acquire the application signal lock.
 * @param  None.
 * @return True in this single-threaded example.
 ******************************************************************************/
static bool signals_lock(void)
{
  return true; // Use a mutex or critical section when sharing signals between tasks.
}

/*******************************************************************************
 * @brief  Release the application signal lock.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void signals_unlock(void)
{
  // Release the same lock here.
}
