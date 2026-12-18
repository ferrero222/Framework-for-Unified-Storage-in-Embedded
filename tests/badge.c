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
#include "flash.h"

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
FUSE_TABLE(static const fuse_settings_entry_t, badge_fields,
  // ID Key                         Type          Access   Size             Initial               Range (min, max)           Validate  User
  { 0,  "accel_movement_threshold", FUSE_TYPE_U8, FUSE_RW, sizeof(uint8_t), &(const uint8_t){5},  { .integer = { 1, 127 } }, NULL,     NULL },
  { 1,  "accel_impact_threshold",   FUSE_TYPE_U8, FUSE_RW, sizeof(uint8_t), &(const uint8_t){65}, { .integer = { 1, 127 } }, NULL,     NULL }
);

static const fuse_settings_config_t badge_config =
{
  .partition = FUSE_PART_SETTINGS,
  .table = badge_fields,
  .count = badge_fields_count,
  .consumers = NULL,
  .consumer_count = 0U,
  .version = 1U,
  .flags = FUSE_SETTINGS_NONE,
  .lock = NULL,
  .unlock = NULL
};

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Verify Badge defaults, garbage collection and restart.
 * @param  None.
 * @return Zero on success. An assertion stops the test on failure.
 ******************************************************************************/
int main(void)
{
  test_flash_blank();
  fuse_settings_report_t r =
  {
    .state = FUSE_SETTINGS_CLOSED,
    .status = FUSE_NOT_READY,
    .created = false,
    .rebuilt = false,
    .schema_written = false,
    .repaired = false,
    .restored = 0U,
    .recovered = false
  };
  fuse_settings_probe_t p =
  {
    .schema_status = FUSE_NOT_READY,
    .provision_status = FUSE_NOT_READY,
    .version = 0U,
    .compatible = false,
    .provisioned = false
  };
  uint8_t a = 0, b = 0;
  fuse_settings_config_t bad = badge_config;
  bad.count = 0U;
  assert(fuse_settings_init(&bad) == FUSE_CONFIG);
  assert(fuse_settings_init(&badge_config) == FUSE_OK);
  assert(test_flash_probe(&p) == FUSE_EMPTY);
  assert(fuse_settings_open(&r) == FUSE_OK && r.created && r.restored == 2);
  assert(fuse_settings_get(0, &a, sizeof a) == FUSE_OK && a == 5);
  assert(fuse_settings_get(1, &b, sizeof b) == FUSE_OK && b == 65);
  bool provisioned = false;
  assert(fuse_settings_provisioned_get(&provisioned) == FUSE_CONFIG);
  assert(fuse_settings_provisioned_set(true) == FUSE_CONFIG);
  for(uint32_t i = 0; i < 500; ++i)
  {
    a = 1 + (i % 126);
    assert(fuse_settings_set(0, &a, sizeof a) == FUSE_OK);
  }
  assert(fuse_settings_close() == FUSE_OK);
  assert(test_flash_probe(&p) == FUSE_OK && p.compatible);
  assert(fuse_settings_open(&r) == FUSE_OK && !r.repaired);
  assert(fuse_settings_get(0, &b, sizeof b) == FUSE_OK && b == a);
  puts("PASS Badge: defaults, 500 updates, GC, reboot");
}
