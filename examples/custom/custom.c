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
#include "custom.h"
#include "fuse_kv.h"

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
#define CUSTOM_BOOT_KEY "boots"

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
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Increment the persistent boot counter once during startup.
 * @param  count Receives the updated counter on success.
 * @return FUSE_OK, FUSE_ARGUMENT, FUSE_RANGE on overflow or a KV error.
 ******************************************************************************/
fuse_status_t custom_count_boot(uint32_t* count)
{
  if(!count) return FUSE_ARGUMENT;
  uint32_t boots = 0U;
  fuse_status_t status = fuse_kv_read(FUSE_PART_CUSTOM, CUSTOM_BOOT_KEY, &boots, sizeof boots);
  if(status != FUSE_OK && status != FUSE_ABSENT) return status;
  if(boots == UINT32_MAX) return FUSE_RANGE;

  ++boots;
  status = fuse_kv_write(FUSE_PART_CUSTOM, CUSTOM_BOOT_KEY, &boots, sizeof boots);
  if(status == FUSE_OK) *count = boots;
  return status;
}
