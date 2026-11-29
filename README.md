# INA238 Driver for STM32 HAL

[Русская документация](README_RUS.md) · [Changelog](CHANGELOG.md)

A small INA238 voltage, current, power and die-temperature driver for STM32 HAL. Each physical device has its own handle, so several sensors can share an I2C peripheral or use different peripherals. The driver has no global device state or dynamic allocation.

The register map, operating modes and calibration are based on the official [Texas Instruments INA238 datasheet, SLYS025B (May 2025)](https://www.ti.com/lit/ds/symlink/ina238.pdf), particularly sections 6.6 and 7.1.2. The INA226 project supplied the structural reference; this driver supports INA238 only.

## Files and integration

| File | Purpose |
|---|---|
| `ina238.h` | Public types, register constants and documented API |
| `ina238.c` | Blocking HAL I2C transport, configuration and conversion |
| `example.c` | Optional short example for two R015 modules on I2C2 |
| `LICENSE` | MIT license |

Add `ina238.c` and `ina238.h` to your application and configure the include path. Add `example.c` only if you want to use its integration functions. It is not another `main()`.

Include the HAL types before the public driver header:

```c
#include "main.h"
#include "ina238.h"
```

By default, `ina238.c` includes `main.h`. To select another HAL header, compile it with, for example:

```text
-DINA238_HAL_HEADER='"stm32g0xx_hal.h"'
```

The driver uses `HAL_I2C_IsDeviceReady`, `HAL_I2C_Mem_Read`, `HAL_I2C_Mem_Write` and `HAL_I2C_GetError`. All operations are blocking. The default timeout is 100 ms **per transfer**, not per complete API call. Override `INA238_I2C_TIMEOUT_MS` consistently when compiling the driver if necessary. Reset uses at most ten register polls. No internal `HAL_Delay()` is used.

Enable I2C in CubeMX and initialize the HAL peripheral before calling the driver. The application selects the bus speed; the driver does not change it. Serialize access when tasks or other drivers share the same peripheral, and do not call these blocking functions from an interrupt.

## Minimal measurement example

After `MX_I2C2_Init()`:

```c
INA238_Handle_t ina;
INA238_Data_t data;
INA238_Status_t status;

status = INA238_Init(&ina, &hi2c2, INA238_ADDR_GND_GND,
                     0.015f, 9.0f, INA238_SHUNT_RANGE_163_84_MV);
if (status != INA238_OK)
    Error_Handler();
```

From the main loop:

```c
status = INA238_Read(&ina, &data);
if (status == INA238_OK)
{
    /* data.bus_voltage_mV, data.shunt_voltage_uV */
    /* data.current_mA, data.power_mW, data.temperature_C */
}
HAL_Delay(100U);
```

`Init()` starts continuous conversion of all three ADC channels, with 16-sample averaging and 1052 us per channel. A complete update takes approximately `(1052 + 1052 + 1052) * 16 = 50.496 ms`. Initialization does not wait for the first result; a read immediately afterwards can return reset/previous results. Allow an update interval or check `conversion_ready` through `GetAlertStatus()`.

`Read()` reads five measurement registers and updates the output only after all transfers succeed. It does not read `DIAG_ALRT`, check overflow or acknowledge ALERT. `INA238_OK` here means the registers were read successfully, not that a fresh, fault-free conversion was verified.

## Measurements, signs and shunt selection

| Field | Unit | Meaning |
|---|---|---|
| `bus_voltage_mV` | mV | Nonnegative VBUS voltage relative to GND |
| `shunt_voltage_uV` | uV | Signed voltage `IN+ - IN-` |
| `current_mA` | mA | Signed current through the shunt |
| `power_mW` | mW | Unsigned 24-bit POWER result converted to physical units |
| `temperature_C` | degrees C | Internal die temperature, not ambient temperature |

Current through the shunt from IN+ towards IN- is positive; reverse current is negative. Negative current does not require reversing the bus supply. The bus measurement range is 0–85 V; it is not a bipolar voltage input.

| Shunt range | `ADCRANGE` | Shunt resolution |
|---|---:|---:|
| `INA238_SHUNT_RANGE_163_84_MV` | 0 | 5 uV/LSB |
| `INA238_SHUNT_RANGE_40_96_MV` | 1 | 1.25 uV/LSB |

Bus resolution is 3.125 mV/LSB. Die temperature occupies signed bits 15:4 with a step of 0.125 degrees C. These digital steps describe resolution, not measurement accuracy.

Pass the actual shunt resistance in ohms. `R015` means `0.015` ohm, or 15 milliohms. At 9 A it develops 135 mV and dissipates 1.215 W, so the wider shunt range is required. Confirm the module's shunt power rating and cooling separately; the resistance marking does not specify its wattage.

The requested maximum current is a positive magnitude used for calibration in both directions. It is not a protection threshold. The driver rejects values whose shunt drop exceeds the positive ADC endpoint: 163.835 mV or 40.95875 mV respectively. Keep application headroom for tolerance, noise and transients.

## Addressing and multiple devices

Pass unshifted **7-bit** addresses from `0x40` to `0x4F`. The driver shifts the address for STM32 HAL internally. Address macro suffixes specify A1 and A0 connections: `GND`, `VS`, `SDA` or `SCL`.

```c
INA238_Handle_t ina1;
INA238_Handle_t ina2;

/* A1=GND/A0=GND: 0x40; A1=GND/A0=VS: 0x41. */
INA238_Status_t st1 = INA238_Init(&ina1, &hi2c2, INA238_ADDR_GND_GND,
    0.015f, 9.0f, INA238_SHUNT_RANGE_163_84_MV);
INA238_Status_t st2 = INA238_Init(&ina2, &hi2c2, INA238_ADDR_GND_VS,
    0.015f, 9.0f, INA238_SHUNT_RANGE_163_84_MV);
```

Devices on the same bus need different addresses. Devices on separate buses may use the same address. Each handle stores the peripheral pointer, address, two float scaling coefficients, cached CONFIG/ADC_CONFIG values and initialization state. Do not manually change these fields or modify the sensor's registers outside this driver.

The standalone [example.c](example.c) provides `INA238_ExampleInit()` and `INA238_ExampleProcess()`. Call initialization after `MX_I2C2_Init()` and processing periodically from the main loop. Inspect `ina238_example_data[0..1]` and `ina238_example_status[0..1]` in the debugger. Failed initialization of one module leaves its status visible while the other continues. Successful reads update that module's data; failed reads retain its last data, which must not be treated as a new sample. Volatile result snapshots keep them observable with LTO.

## Public API

All functions return `INA238_Status_t` and take a device handle.

| Function | Operation |
|---|---|
| `INA238_Init()` | Validate parameters, probe, verify IDs, reset, check trim memory, calibrate and start continuous conversion |
| `INA238_Reset()` | Restore hardware defaults and invalidate the handle |
| `INA238_Configure()` | Set averaging, three channel timings and ADC mode |
| `INA238_SetMode()` | Change mode, retaining averaging and timings |
| `INA238_DeInit()` | Request Shutdown and invalidate the handle |
| `INA238_Trigger()` | Repeat the configured triggered sequence |
| `INA238_SetConversionDelay_ms()` | Set initial delay, 0–510 ms in even 2 ms steps |
| `INA238_Read()` | Read all five measurement results |
| `INA238_ConfigureAlert()` | Set conversion-ready signaling, polarity, latch and averaged comparison |
| `INA238_SetAlertLimit()` | Set one of six independent thresholds |
| `INA238_GetAlertStatus()` | Read and acknowledge hardware status once |

The header documents parameters, return values and side effects for every method.

`Configure()` supports averaging counts 1, 4, 16, 64, 128, 256, 512 and 1024; channel times 50, 84, 150, 280, 540, 1052, 2074 and 4120 us; and all hardware channel combinations in triggered/continuous modes, plus Shutdown. Both bus and shunt must be enabled to produce an updated current/power pair. Disabled channels retain their old registers; `Read()` still returns all five fields.

Writing an active ADC mode starts/restarts conversions. Selecting a triggered mode already starts its first sequence; call `Trigger()` for subsequent sequences. To obtain a stable completed set, select a triggered mode, poll `GetAlertStatus()` until its output has `conversion_ready=true`, and then call `Read()`. Continuous register reads can span adjacent cycles because the driver does not freeze the ADC.

`SetMode(..., INA238_MODE_SHUTDOWN)` retains a usable handle, allowing `SetMode()` to resume. `DeInit()` also invalidates the handle, so a new `Init()` is required. Deinitialization preserves thresholds and latched ALERT state and does not deinitialize the HAL peripheral. `Reset()` restores hardware-default continuous operation, not Shutdown; its default calibration is not the application's calibration, so reinitialize before reading.

## Calibration and arithmetic

Register data and bounds use integer types; coefficients and results use `float`. The driver uses no `double`. An STM32 without an FPU can execute the same API using software floating-point routines.

TI INA238 equations, with `Rshunt` in ohms:

```text
K           = 819200000                  for ADCRANGE=0
K           = 4 * 819200000              for ADCRANGE=1
SHUNT_CAL   = K * Current_LSB * Rshunt
Current [A] = signed CURRENT * Current_LSB
Power [W]   = unsigned POWER * 0.2 * Current_LSB
```

The driver conservatively bounds the requested shunt input by one extra ADC code, capped at 32767. It selects integer `SHUNT_CAL` by ceiling division using `CURRENT_code = VSHUNT_code * 4096 / SHUNT_CAL`, valid for either range. The effective `current_lsb_A` is then calculated from the integer calibration actually programmed: `(SHUNT_CAL / K) / Rshunt`. This avoids assuming that a fractional calibration register can be written. Additional checks keep the public full-scale mA/mW results representable as finite floats.

## ALERT and diagnostics

Six thresholds operate independently and simultaneously. Set one without changing the others:

```c
status = INA238_SetAlertLimit(&ina, INA238_ALERT_BUS_OVER, 12000.0f);
if (status != INA238_OK)
    Error_Handler();
status = INA238_ConfigureAlert(&ina, false, false, true, false);
```

This sets a 12 V upper bus threshold and active-low, latched, non-averaged comparison; conversion-ready is not routed to ALERT. Check both operation results in application code. ALERT is open-drain and needs a suitable pull-up.

| Threshold selector | `limit` unit |
|---|---|
| `INA238_ALERT_SHUNT_OVER`, `INA238_ALERT_SHUNT_UNDER` | uV, signed |
| `INA238_ALERT_BUS_OVER`, `INA238_ALERT_BUS_UNDER` | mV, nonnegative |
| `INA238_ALERT_TEMPERATURE_OVER` | degrees C, signed |
| `INA238_ALERT_POWER_OVER` | mW, nonnegative |

Limits are rounded to nearest register code, ties away from zero. The power threshold step is **256 times Power_LSB**, unlike the measurement step. Values must fit the threshold register; register representability is not a guarantee of operation outside the sensor's specified ranges. Keep lower limits below upper limits yourself. There are no per-comparator enable bits; `ConfigureAlert(..., false, false, false, false)` does not disable threshold comparisons. Unchanged limits retain hardware reset values after `Init()`.

Read status explicitly when required:

```c
INA238_AlertStatus_t flags;
status = INA238_GetAlertStatus(&ina, &flags);
if (status == INA238_OK && flags.memory_ok && !flags.overflow)
{
    /* Inspect conversion_ready and the six threshold flags as needed. */
}
```

The snapshot contains `shunt_over`, `shunt_under`, `bus_over`, `bus_under`, `temperature_over`, `power_over`, `conversion_ready`, `overflow` (MATHOF) and `memory_ok` (MEMSTAT). A successful status read returns `INA238_OK` even when a fault flag is set.

Reading DIAG_ALRT clears conversion-ready and acknowledges latched threshold events. Writing its control bits with `ConfigureAlert()` can also clear latched events. Read status before reconfiguring if existing events matter. There is no software event queue. In transparent mode a brief condition can vanish before polling. MATHOF is cleared by a new conversion, not by reading diagnostics. The measurement-only example intentionally omits these checks.

## Errors and state

| Result | Meaning |
|---|---|
| `INA238_OK` | Requested operation succeeded |
| `INA238_ERROR_PARAM` | Invalid pointer, address, numeric value, enum, mode or initialization state |
| `INA238_ERROR_I2C` | HAL bus error or busy peripheral |
| `INA238_ERROR_TIMEOUT` | HAL timeout, HAL error with timeout flag, or reset poll limit reached |
| `INA238_ERROR_NOT_FOUND` | Probe failure without timeout/busy, or unexpected manufacturer/device ID |
| `INA238_ERROR_MEMORY` | Init detected a trim-memory checksum fault |
| `INA238_ERROR_OVERFLOW` | Available for application fault mapping; current driver methods return MATHOF as `flags.overflow` instead |

Invalid Init parameters leave the existing handle and hardware untouched. Once Init starts I2C communication, failure leaves `initialized=false`. Every failed register write also invalidates the handle because hardware may have accepted part of the write. A read failure leaves initialization intact and output data unchanged. Reinitialize after reset, deinitialization or a failed write; read failures can be retried according to application policy.

## Validation

Hardware testing reported by the author on 2026-11-29: STM32G030F6, two INA238 modules at `0x40` and `0x41`, R015 shunts, I2C2 Fast Mode at 400 kHz. Bus-voltage measurements and positive/negative current readings were confirmed to agree with the test setup. No quantified accuracy characterization or full-range 9 A qualification was recorded. Power, die temperature, ALERT, triggered operation and the narrow shunt range have not yet been separately verified on hardware.

Local regression tests cover calibration sweeps in both ranges, signed conversions, 24-bit power, status side effects, ADC modes, delays, reset/deinitialization, parameter validation, injected bus failures and device isolation. They passed with strict compiler warnings and AddressSanitizer/UndefinedBehaviorSanitizer. The local test suite is not distributed with this repository.

Software simulation complements hardware testing; it does not characterize sensor accuracy. Code comments use English. STM32G030 Debug and Release builds have also been checked. LTO can reduce a particular application's Flash usage, but size depends on its call sites and compiler settings.

## Author and license

Author and copyright holder: **Yuriy Yaremchuk**. OpenAI Codex assisted with implementation, review and documentation. Hardware test observations above were provided by the author.

MIT License. See [LICENSE](LICENSE).
