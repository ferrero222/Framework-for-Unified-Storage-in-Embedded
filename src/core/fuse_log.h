/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
#ifndef FUSE_LOG_H
#define FUSE_LOG_H

/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "fuse_cfg.h"
#include <stdint.h>

/*******************************************************************************
 * Global pre-processor symbols/macros ('#define')
 ******************************************************************************/
#define FUSE_LOG_NONE     0
#define FUSE_LOG_ERROR    1
#define FUSE_LOG_WARNING  2
#define FUSE_LOG_INFO     3
#define FUSE_LOG_DEBUG    4

#ifndef FUSE_LOG_LEVEL
#define FUSE_LOG_LEVEL FUSE_LOG_NONE
#endif

#if FUSE_LOG_LEVEL < FUSE_LOG_NONE || FUSE_LOG_LEVEL > FUSE_LOG_DEBUG
#error "Invalid FUSE_LOG_LEVEL"
#endif

#if FUSE_LOG_LEVEL >= FUSE_LOG_ERROR
#define FUSE_LOGE(...) fuse_log(FUSE_LOG_ERROR, __VA_ARGS__)
#else
#define FUSE_LOGE(...) ((void)0)
#endif

#if FUSE_LOG_LEVEL >= FUSE_LOG_WARNING
#define FUSE_LOGW(...) fuse_log(FUSE_LOG_WARNING, __VA_ARGS__)
#else
#define FUSE_LOGW(...) ((void)0)
#endif

#if FUSE_LOG_LEVEL >= FUSE_LOG_INFO
#define FUSE_LOGI(...) fuse_log(FUSE_LOG_INFO, __VA_ARGS__)
#else
#define FUSE_LOGI(...) ((void)0)
#endif

#if FUSE_LOG_LEVEL >= FUSE_LOG_DEBUG
#define FUSE_LOGD(...) fuse_log(FUSE_LOG_DEBUG, __VA_ARGS__)
#else
#define FUSE_LOGD(...) ((void)0)
#endif

/*******************************************************************************
 * Global type definitions ('typedef')
 ******************************************************************************/
typedef uint8_t fuse_log_level_t;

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
 * @brief  Forward a diagnostic message to the application. Never call FUSE here.
 * @param  level Severity of the message.
 * @param  module Source module.
 * @param  format Format string followed by its arguments.
 * @return None.
 ******************************************************************************/
extern void fuse_log(fuse_log_level_t level, const char* module, const char* format, ...);

#endif /* FUSE_LOG_H */
