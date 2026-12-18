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
#include "fuse_raw.h"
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
/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Count one boot in KV and test a dedicated RAW scratch sector.
 * @param  None.
 * @return Zero on success or one on failure.
 ******************************************************************************/
int main(void)
{
  // The application owns the KV database and the counter update.
  uint32_t boots = 0U;
  if(fuse_kv_open(FUSE_PART_CUSTOM) != FUSE_OK) return 1;
  if(custom_count_boot(&boots) != FUSE_OK) return 1;
  if(fuse_kv_close(FUSE_PART_CUSTOM) != FUSE_OK) return 1;
  printf("Boot count: %lu\n", (unsigned long)boots);

  // Only the scratch sector is erased. The DFU image remains untouched.
  uint32_t saved = 0U;
  if(fuse_raw_erase(FUSE_PART_SCRATCH, 0U, FAL_NOR_SECTOR_SIZE) != FUSE_OK) return 1;
  if(fuse_raw_write(FUSE_PART_SCRATCH, 0U, &boots, sizeof boots) != FUSE_OK) return 1;
  if(fuse_raw_read(FUSE_PART_SCRATCH, 0U, &saved, sizeof saved) != FUSE_OK) return 1;
  return saved == boots ? 0 : 1;
}
