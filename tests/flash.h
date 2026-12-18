/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef TEST_FLASH_H
#define TEST_FLASH_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "fuse_settings.h"
#include <assert.h>
#include <string.h>
#include <flashdb.h>

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
#ifdef NDEBUG
#error "FUSE tests require active assertions"
#endif

/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
typedef struct
{
  uint8_t memory[FUSE_LENGTH];
  uint8_t before[FUSE_LENGTH];
  uint32_t reads, writes, erases;
  uint32_t fail_read, fail_write, fail_erase;
} test_flash_ctx_t;

/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions ('extern')
 ******************************************************************************/
/*******************************************************************************
 * Global function prototypes (definition in C source)
 ******************************************************************************/
/*******************************************************************************
 * @brief  Access the simulated device for fault injection.
 * @param  None.
 * @return Pointer to the test-owned flash context.
 ******************************************************************************/
extern test_flash_ctx_t* test_flash_get(void);

/*******************************************************************************
 * @brief  Fill the test partition with the erased byte pattern.
 * @param  None.
 * @return None.
 ******************************************************************************/
extern void test_flash_blank(void);

/*******************************************************************************
 * @brief  Inspect metadata and verify zero writes, zero erases and identical flash bytes.
 * @param  out Receives the settings metadata.
 * @return The original FUSE probe status.
 ******************************************************************************/
extern fuse_status_t test_flash_probe(fuse_settings_probe_t* out);

#endif /* TEST_FLASH_H */
