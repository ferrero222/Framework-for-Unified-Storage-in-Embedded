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
extern const fuse_sensors_config_t sensors_config;

/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Register one sensor and read its latest measurement.
 * @param  None.
 * @return Zero on success or one on failure.
 ******************************************************************************/
int main(void)
{
  if(fuse_sensors_init(&sensors_config) != FUSE_OK) return 1;
  if(fuse_sensors_open() != FUSE_OK) return 1;

  // Save the sensor configuration in slot 7.
  const fuse_id_t slot = 7U;
  const sensor_config_t battery =
  {
    .type = SENSOR_ADC,
    .name = "battery_mv",
    .source.adc = { .channel = 0U, .multiplier = 4U }
  };
  if(fuse_sensors_set(slot, &battery, sizeof battery) != FUSE_OK) return 1;

  // Read the configuration and scale one sample from ADC channel 0.
  sensor_config_t sensor = { .type = SENSOR_NONE, .name = "", .source.adc = { .channel = 0U, .multiplier = 0U } };
  if(fuse_sensors_get(slot, &sensor, sizeof sensor) != FUSE_OK) return 1;

  const uint32_t adc_mv = 3100U;
  const uint32_t measured = adc_mv * sensor.source.adc.multiplier;
  if(fuse_sensors_write(slot, &measured, sizeof measured) != FUSE_OK) return 1;

  // Read the current value from RAM.
  uint32_t value = 0U;
  if(fuse_sensors_read(slot, &value, sizeof value, NULL) != FUSE_OK) return 1;
  printf("%s = %lu mV\n", sensor.name, (unsigned long)value);

  return fuse_sensors_close() == FUSE_OK ? 0 : 1;
}
