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
#include "fuse_log.h"
#include <stdarg.h>
#include <stdio.h>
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
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
#if FUSE_LOG_LEVEL != FUSE_LOG_NONE
/*******************************************************************************
 * @brief  Forward a diagnostic message to the application. Never call FUSE here.
 * @param  level Severity of the message.
 * @param  module Source module.
 * @param  format Format string followed by its arguments.
 * @return None.
 ******************************************************************************/
void fuse_log(fuse_log_level_t level, const char* module, const char* format, ...)
{
  static const char* const labels[] = { "OFF", "ERR", "WRN", "INF", "DBG" };
  if(level == FUSE_LOG_NONE || level > FUSE_LOG_LEVEL) return;

  va_list args;
  va_start(args, format);
  printf("[FUSE][%s][%s] ", module, labels[level]);
  vprintf(format, args);
  const size_t length = strlen(format);
  if(!length || format[length - 1U] != '\n') putchar('\n');
  va_end(args);
}
#endif
