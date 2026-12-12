#pragma once

// For backwards compatibility
typedef enum {
    PWR_CAL_MULTIPLY,
    PWR_CAL_DIVIDE
} pwr_cal_type_t;

void PwrCal_Init(pwr_cal_type_t type, float default_voltage_cal,
                 float default_current_cal, float default_power_cal);
void PwrCal_Scale(int raw_voltage, float raw_current, int raw_power,
                  float *real_voltage, float *real_current, float *real_power);
// Fractional raw samples, such as pulse frequencies normalized to one second.
void PwrCal_ScaleFloat(float raw_voltage, float raw_current, float raw_power,
                      float *real_voltage, float *real_current, float *real_power);
// Discard samples from a previous acquisition/pin configuration, not calibration.
void PwrCal_ResetSamples(void);
float PwrCal_ScalePowerOnly(int raw_power);
