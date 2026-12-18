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
#include "collections.h"
#include "fuse_collections.h"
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
extern const fuse_collections_config_t collections_config;

/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Add, update, read and remove one profile.
 * @param  None.
 * @return Zero on success or one on failure.
 ******************************************************************************/
int main(void)
{
  if(fuse_collections_init(&collections_config) != FUSE_OK) return 1;
  if(fuse_collections_open() != FUSE_OK) return 1;

  // Add a profile and keep the index assigned by FUSE.
  profile_t profile =
  {
    .period_ms  = 500U,
    .brightness = 75U,
    .enabled    = 1U
  };
  uint16_t index = 0U;
  if(fuse_collections_add(COLLECTION_PROFILES, &profile, sizeof profile, &index) != FUSE_OK) return 1;

  // Update and read the same profile.
  profile.brightness = 40U;
  if(fuse_collections_set(COLLECTION_PROFILES, index, &profile, sizeof profile) != FUSE_OK) return 1;

  profile_t saved = { .period_ms = 0U, .brightness = 0U, .enabled = 0U };
  if(fuse_collections_get(COLLECTION_PROFILES, index, &saved, sizeof saved) != FUSE_OK) return 1;
  printf("Profile %u: %u%% brightness\n", (unsigned)index, (unsigned)saved.brightness);

  // Release the slot for the next run.
  if(fuse_collections_remove(COLLECTION_PROFILES, index) != FUSE_OK) return 1;
  return fuse_collections_close() == FUSE_OK ? 0 : 1;
}
