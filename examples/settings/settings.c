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
#include "settings.h"
#include "fuse_settings_config.h"
#include "system.h"
#include "display.h"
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
 * Local function prototypes
 ******************************************************************************/
static bool settings_lock(void);
static void settings_unlock(void);
static bool validate_choice(const void* bytes, size_t size, const void* user);
static bool validate_step(const void* bytes, size_t size, const void* user);

/*******************************************************************************
 * User Ext
 ******************************************************************************/
typedef struct
{
  const uint8_t* values;
  size_t count;
} settings_choices_t;

// The last column of the table passes these parameters to each validator.
static const uint8_t retry_values[] = { 0U, 1U, 3U, 5U };
static const settings_choices_t retry_choices =
{
  .values = retry_values,
  .count  = sizeof retry_values / sizeof retry_values[0]
};

static const uint8_t brightness_step = 5U;

/*******************************************************************************
 * Settings table
 ******************************************************************************/
FUSE_TABLE(static const fuse_settings_entry_t, settings,
  /*-----------[ID]--------------------[KEY]----------------[TYPE]------[ACCESS]-----[SIZE]--------------[DEFAULT]-----------------[RANGE(min, max)]---------[VALIDATE CB]------[USER EXT]--*/
  { SETTING_SYSTEM_ENABLED,     "system.enabled",     FUSE_TYPE_BOOL, FUSE_RW, sizeof(uint8_t),  &(const uint8_t) {1U},    {.integer = {    0,     1 }}, NULL,              NULL             },
  { SETTING_SYSTEM_PERIOD_MS,   "system.period_ms",   FUSE_TYPE_U32,  FUSE_RW, sizeof(uint32_t), &(const uint32_t){1000U}, {.integer = {   10, 60000 }}, NULL,              NULL             },
  { SETTING_SYSTEM_TIMEOUT_MS,  "system.timeout_ms",  FUSE_TYPE_U16,  FUSE_RW, sizeof(uint16_t), &(const uint16_t){500U},  {.integer = {    1, 10000 }}, NULL,              NULL             },
  { SETTING_SYSTEM_RETRIES,     "system.retries",     FUSE_TYPE_U8,   FUSE_RW, sizeof(uint8_t),  &(const uint8_t) {3U},    {.integer = {    0,     5 }}, validate_choice,   &retry_choices   },
  { SETTING_SYSTEM_OFFSET,      "system.offset",      FUSE_TYPE_I16,  FUSE_RW, sizeof(int16_t),  &(const int16_t) {0},     {.integer = { -100,   100 }}, NULL,              NULL             },
  { SETTING_DISPLAY_ENABLED,    "display.enabled",    FUSE_TYPE_BOOL, FUSE_RW, sizeof(uint8_t),  &(const uint8_t) {1U},    {.integer = {    0,     1 }}, NULL,              NULL             },
  { SETTING_DISPLAY_BRIGHTNESS, "display.brightness", FUSE_TYPE_U8,   FUSE_RW, sizeof(uint8_t),  &(const uint8_t) {75U},   {.integer = {    0,   100 }}, validate_step,     &brightness_step },
  { SETTING_DISPLAY_CONTRAST,   "display.contrast",   FUSE_TYPE_U8,   FUSE_RW, sizeof(uint8_t),  &(const uint8_t) {50U},   {.integer = {    0,   100 }}, NULL,              NULL             },
  { SETTING_DISPLAY_INVERTED,   "display.inverted",   FUSE_TYPE_BOOL, FUSE_RW, sizeof(uint8_t),  &(const uint8_t) {0U},    {.integer = {    0,     1 }}, NULL,              NULL             },
  { SETTING_DISPLAY_SLEEP_S,    "display.sleep_s",    FUSE_TYPE_U16,  FUSE_RW, sizeof(uint16_t), &(const uint16_t){60U},   {.integer = {    0,  3600 }}, NULL,              NULL             }
  /*----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------*/
);

/*******************************************************************************
 * Settings consumers
 ******************************************************************************/
FUSE_TABLE(static const fuse_settings_consumer_t* const, consumers,
  &system_consumer,
  &display_consumer
);

/*******************************************************************************
 * Settings configuration
 ******************************************************************************/
const fuse_settings_config_t settings_config =
{
  .partition      = FUSE_PART_SETTINGS,
  .table          = settings,
  .count          = settings_count,
  .consumers      = consumers,
  .consumer_count = consumers_count,
  .version        = 1U,
  .flags          = FUSE_SETTINGS_PROVISIONING | FUSE_SETTINGS_REPAIR_ON_READ,
  .lock           = settings_lock,
  .unlock         = settings_unlock
};

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Acquire the application settings lock.
 * @param  None.
 * @return True in this single-threaded example.
 * @note   Use a mutex for concurrent access. Flash operations can take time.
 ******************************************************************************/
static bool settings_lock(void)
{
  return true;
}

/*******************************************************************************
 * @brief  Release the Settings lock.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void settings_unlock(void)
{
  // Release the same lock here.
}

/*******************************************************************************
 * Settings validators
 ******************************************************************************/
/*******************************************************************************
 * @brief  Accept an unsigned byte from the configured list.
 * @param  bytes Proposed value.
 * @param  size Value size in bytes.
 * @param  user Pointer to the allowed values and their count.
 * @return True if the list contains the proposed value.
 ******************************************************************************/
static bool validate_choice(const void* bytes, size_t size, const void* user)
{
  const settings_choices_t* choices = user;
  if(!bytes || size != sizeof(uint8_t) || !choices || !choices->values) return false;
  return memchr(choices->values, *(const uint8_t*)bytes, choices->count) != NULL;
}

/*******************************************************************************
 * @brief  Check that an unsigned byte is a multiple of the configured step.
 * @param  bytes Proposed value.
 * @param  size Value size in bytes.
 * @param  user Pointer to the step supplied by the setting descriptor.
 * @return True for a nonzero step that divides the value exactly.
 ******************************************************************************/
static bool validate_step(const void* bytes, size_t size, const void* user)
{
  if(!bytes || size != sizeof(uint8_t) || !user) return false;
  const uint8_t value = *(const uint8_t*)bytes;
  const uint8_t step = *(const uint8_t*)user;
  return step != 0U && value % step == 0U;
}
