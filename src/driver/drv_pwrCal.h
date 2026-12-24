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
// BL0937 calibrates in Hz, but applies PowerMax to the legacy scaled count.
void PwrCal_ScalePulses(float voltageHz, float currentHz, float powerPulses,
                        float ticksPerSecond, float ticks,
                        float *voltage, float *current, float *power);
// Discard samples from a previous acquisition/pin configuration, not calibration.
void PwrCal_ResetSamples(void);
float PwrCal_ScalePowerOnly(int raw_power);
