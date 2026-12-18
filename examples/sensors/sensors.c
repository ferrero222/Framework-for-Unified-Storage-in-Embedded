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
#include "sensors.h"
#include "fuse_sensors.h"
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
static bool sensors_validate(fuse_id_t id, const void* data, size_t size);
static bool sensors_lock(void);
static void sensors_unlock(void);

/*******************************************************************************
 * Sensor slots
 ******************************************************************************/
// Every slot can hold any supported sensor type. Only the configuration is persistent.
static sensor_config_t configs[FUSE_SENSORS_MAX_COUNT];
static uint32_t values[FUSE_SENSORS_MAX_COUNT];

FUSE_TABLE(static const fuse_sensor_slot_t, sensors,
  /*-[ID]----[KEY]--------[CONFIG SIZE]---------[CONFIG]------[VALUE SIZE]-----[VALUE]----*/
  {  0U, "sensor.00", sizeof(sensor_config_t), &configs[ 0], sizeof(uint32_t), &values[ 0] },
  {  1U, "sensor.01", sizeof(sensor_config_t), &configs[ 1], sizeof(uint32_t), &values[ 1] },
  {  2U, "sensor.02", sizeof(sensor_config_t), &configs[ 2], sizeof(uint32_t), &values[ 2] },
  {  3U, "sensor.03", sizeof(sensor_config_t), &configs[ 3], sizeof(uint32_t), &values[ 3] },
  {  4U, "sensor.04", sizeof(sensor_config_t), &configs[ 4], sizeof(uint32_t), &values[ 4] },
  {  5U, "sensor.05", sizeof(sensor_config_t), &configs[ 5], sizeof(uint32_t), &values[ 5] },
  {  6U, "sensor.06", sizeof(sensor_config_t), &configs[ 6], sizeof(uint32_t), &values[ 6] },
  {  7U, "sensor.07", sizeof(sensor_config_t), &configs[ 7], sizeof(uint32_t), &values[ 7] },
  {  8U, "sensor.08", sizeof(sensor_config_t), &configs[ 8], sizeof(uint32_t), &values[ 8] },
  {  9U, "sensor.09", sizeof(sensor_config_t), &configs[ 9], sizeof(uint32_t), &values[ 9] },
  { 10U, "sensor.10", sizeof(sensor_config_t), &configs[10], sizeof(uint32_t), &values[10] },
  { 11U, "sensor.11", sizeof(sensor_config_t), &configs[11], sizeof(uint32_t), &values[11] },
  { 12U, "sensor.12", sizeof(sensor_config_t), &configs[12], sizeof(uint32_t), &values[12] },
  { 13U, "sensor.13", sizeof(sensor_config_t), &configs[13], sizeof(uint32_t), &values[13] },
  { 14U, "sensor.14", sizeof(sensor_config_t), &configs[14], sizeof(uint32_t), &values[14] },
  { 15U, "sensor.15", sizeof(sensor_config_t), &configs[15], sizeof(uint32_t), &values[15] },
  { 16U, "sensor.16", sizeof(sensor_config_t), &configs[16], sizeof(uint32_t), &values[16] },
  { 17U, "sensor.17", sizeof(sensor_config_t), &configs[17], sizeof(uint32_t), &values[17] },
  { 18U, "sensor.18", sizeof(sensor_config_t), &configs[18], sizeof(uint32_t), &values[18] },
  { 19U, "sensor.19", sizeof(sensor_config_t), &configs[19], sizeof(uint32_t), &values[19] },
  { 20U, "sensor.20", sizeof(sensor_config_t), &configs[20], sizeof(uint32_t), &values[20] },
  { 21U, "sensor.21", sizeof(sensor_config_t), &configs[21], sizeof(uint32_t), &values[21] },
  { 22U, "sensor.22", sizeof(sensor_config_t), &configs[22], sizeof(uint32_t), &values[22] },
  { 23U, "sensor.23", sizeof(sensor_config_t), &configs[23], sizeof(uint32_t), &values[23] },
  { 24U, "sensor.24", sizeof(sensor_config_t), &configs[24], sizeof(uint32_t), &values[24] },
  { 25U, "sensor.25", sizeof(sensor_config_t), &configs[25], sizeof(uint32_t), &values[25] },
  { 26U, "sensor.26", sizeof(sensor_config_t), &configs[26], sizeof(uint32_t), &values[26] },
  { 27U, "sensor.27", sizeof(sensor_config_t), &configs[27], sizeof(uint32_t), &values[27] },
  { 28U, "sensor.28", sizeof(sensor_config_t), &configs[28], sizeof(uint32_t), &values[28] },
  { 29U, "sensor.29", sizeof(sensor_config_t), &configs[29], sizeof(uint32_t), &values[29] },
  { 30U, "sensor.30", sizeof(sensor_config_t), &configs[30], sizeof(uint32_t), &values[30] },
  { 31U, "sensor.31", sizeof(sensor_config_t), &configs[31], sizeof(uint32_t), &values[31] }
  /*--------------------------------------------------------------------------------------*/
);

/*******************************************************************************
 * Sensors configuration
 ******************************************************************************/
const fuse_sensors_config_t sensors_config =
{
  .partition = FUSE_PART_SENSORS,
  .table     = sensors,
  .count     = sensors_count,
  .flags     = FUSE_SENSORS_SKIP_INVALID,
  .validate  = sensors_validate,
  .lock      = sensors_lock,
  .unlock    = sensors_unlock
};

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Check the stored sensor type and the name before use.
 * @param  id Slot ID.
 * @param  data Sensor configuration.
 * @param  size Description size.
 * @return True for a supported description.
 ******************************************************************************/
static bool sensors_validate(fuse_id_t id, const void* data, size_t size)
{
  (void)id;
  if(size != sizeof(sensor_config_t)) return false;
  const sensor_config_t* sensor = data;
  if(sensor->type < SENSOR_CAN || sensor->type > SENSOR_MODBUS) return false;
  return sensor->name[0] && memchr(sensor->name, 0, sizeof sensor->name);
}

/*******************************************************************************
 * @brief  Acquire the application lock.
 * @param  None.
 * @return True in this single-threaded example.
 ******************************************************************************/
static bool sensors_lock(void)
{
  return true; // Replace with a module mutex when using multiple tasks.
}

/*******************************************************************************
 * @brief  Release the application lock.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void sensors_unlock(void)
{
  // Release the same mutex here.
}

