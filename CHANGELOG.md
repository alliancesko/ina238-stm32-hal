# Changelog

[Русская версия](CHANGELOG_RUS.md)

## Unreleased — initial publication

- Standalone INA238 driver for STM32 HAL, based on TI datasheet SLYS025B.
- Independent device handles and unshifted 7-bit I2C addresses.
- Bus voltage, signed shunt voltage/current, 24-bit power and die temperature.
- Both shunt ranges, automatic integer calibration and float result scaling.
- Continuous, triggered and Shutdown modes; averaging, channel timings and initial delay.
- Six independent ALERT thresholds and explicit hardware diagnostic status reads.
- Reset and deinitialization with documented state and communication-error behavior.
- English API/source comments, English/Russian README and a short two-device example.
- Author-reported hardware checks: STM32G030F6, two R015 modules at 0x40/0x41,
  400 kHz I2C, correct bus-voltage and positive/negative current readings.
- Local regression checks cover calibration, conversions, hardware flags, bus errors
  and independent devices. The local test suite is not included in the distribution.

This is a separate INA238 API. It does not provide INA226 compatibility.
