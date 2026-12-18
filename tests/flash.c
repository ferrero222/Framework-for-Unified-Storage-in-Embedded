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
#if defined(LOGGER) || defined(BADGE)
#define TEST_BLOCK_SIZE 4096U
#else
#define TEST_BLOCK_SIZE 1024U
#endif

/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
static test_flash_ctx_t test_flash_ctx_s =
{
  .memory = {0},
  .before = {0},
  .reads = 0U,
  .writes = 0U,
  .erases = 0U,
  .fail_read = 0U,
  .fail_write = 0U,
  .fail_erase = 0U
};

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Check that a driver request stays inside the configured partition.
 * @param  offset Device-relative byte offset.
 * @param  size Requested byte count.
 * @return Array index relative to the partition.
 ******************************************************************************/
static size_t test_flash_offset(long offset, size_t size)
{
  assert(offset >= (long)FUSE_OFFSET);
  size_t pos = (size_t)offset - FUSE_OFFSET;
  assert(pos <= FUSE_LENGTH && size <= FUSE_LENGTH - pos);
  return pos;
}

/*******************************************************************************
 * @brief  Read from simulated flash.
 * @param  offset Device-relative byte offset.
 * @param  out Destination buffer.
 * @param  size Requested byte count.
 * @return Transferred bytes or -1 on an injected failure.
 ******************************************************************************/
static int test_flash_read_bytes(long offset, uint8_t* out, size_t size)
{
  test_flash_ctx_t* flash = test_flash_get();
  size_t pos = test_flash_offset(offset, size);
  if(++flash->reads == flash->fail_read) return -1;
  memcpy(out, flash->memory + pos, size);
  return (int)size;
}

/*******************************************************************************
 * @brief  Program the simulated flash using one-to-zero transitions.
 * @param  offset Device-relative byte offset.
 * @param  in Source buffer.
 * @param  size Requested byte count.
 * @return Transferred bytes or -1 on an injected failure.
 ******************************************************************************/
static int test_flash_write_bytes(long offset, const uint8_t* in, size_t size)
{
  test_flash_ctx_t* flash = test_flash_get();
  size_t pos = test_flash_offset(offset, size);
  if(FUSE_WRITE_GRAN == 32) assert(!((pos | size) & 3U));
  if(++flash->writes == flash->fail_write) return -1;
  for(size_t i = 0; i < size; ++i) flash->memory[pos + i] &= in[i];
  return (int)size;
}

/*******************************************************************************
 * @brief  Erase whole simulated sectors.
 * @param  offset Device-relative byte offset.
 * @param  size Requested byte count.
 * @return Transferred bytes or -1 on an injected failure.
 ******************************************************************************/
static int test_flash_erase_bytes(long offset, size_t size)
{
  test_flash_ctx_t* flash = test_flash_get();
  size_t pos = test_flash_offset(offset, size);
  assert(!(pos % TEST_BLOCK_SIZE) && !(size % TEST_BLOCK_SIZE));
  if(++flash->erases == flash->fail_erase) return -1;
  memset(flash->memory + pos, 0xff, size);
  return (int)size;
}

/*******************************************************************************
 * FAL device descriptor
 ******************************************************************************/
const struct fal_flash_dev test_device =
{
  .name = "test",
  .addr = 0U,
  .len = FUSE_OFFSET + FUSE_LENGTH + TEST_BLOCK_SIZE,
  .blk_size = TEST_BLOCK_SIZE,
  .write_gran = FUSE_WRITE_GRAN,
  .ops = { .init = NULL, .read = test_flash_read_bytes, .write = test_flash_write_bytes, .erase = test_flash_erase_bytes }
};

/*******************************************************************************
 * @brief  Fill the test partition with the erased byte pattern.
 * @param  None.
 * @return None.
 ******************************************************************************/
void test_flash_blank(void)
{
  test_flash_ctx_t* flash = test_flash_get();
  memset(flash->memory, UINT8_MAX, sizeof flash->memory);
}

/*******************************************************************************
 * @brief  Inspect metadata and verify zero writes, zero erases and identical flash bytes.
 * @param  out Receives the settings metadata.
 * @return The original FUSE probe status.
 ******************************************************************************/
fuse_status_t test_flash_probe(fuse_settings_probe_t* out)
{
  test_flash_ctx_t* flash = test_flash_get();
  memcpy(flash->before, flash->memory, sizeof flash->memory);
  uint32_t w = flash->writes, e = flash->erases;
  fuse_status_t s = fuse_settings_probe(out);
  assert(flash->writes == w && flash->erases == e && !memcmp(flash->memory, flash->before, sizeof flash->memory));
  return s;
}

/*******************************************************************************
 * Context wrappers
 ******************************************************************************/
test_flash_ctx_t* test_flash_get(void) { return &test_flash_ctx_s; }
