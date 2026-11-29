/**
 * @file ina238.h
 * @brief Blocking, multi-device INA238 driver for STM32 HAL.
 *
 * Based on TI INA238 datasheet SLYS025B, sections 6.6 and 7.1.2.
 * Include main.h or the STM32 HAL header before this file so that
 * I2C_HandleTypeDef is defined. Each physical sensor requires its own handle.
 * The application must serialize access to a shared I2C peripheral.
 */
#ifndef INA238_H
#define INA238_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 7-bit addresses; macro suffixes specify A1 and A0 connections. */
#define INA238_ADDR_GND_GND 0x40U
#define INA238_ADDR_GND_VS 0x41U
#define INA238_ADDR_GND_SDA 0x42U
#define INA238_ADDR_GND_SCL 0x43U
#define INA238_ADDR_VS_GND 0x44U
#define INA238_ADDR_VS_VS 0x45U
#define INA238_ADDR_VS_SDA 0x46U
#define INA238_ADDR_VS_SCL 0x47U
#define INA238_ADDR_SDA_GND 0x48U
#define INA238_ADDR_SDA_VS 0x49U
#define INA238_ADDR_SDA_SDA 0x4AU
#define INA238_ADDR_SDA_SCL 0x4BU
#define INA238_ADDR_SCL_GND 0x4CU
#define INA238_ADDR_SCL_VS 0x4DU
#define INA238_ADDR_SCL_SDA 0x4EU
#define INA238_ADDR_SCL_SCL 0x4FU

/* INA238 register addresses, not compatible with INA226. */
#define INA238_REG_CONFIG 0x00U
#define INA238_REG_ADC_CONFIG 0x01U
#define INA238_REG_SHUNT_CAL 0x02U
#define INA238_REG_VSHUNT 0x04U
#define INA238_REG_VBUS 0x05U
#define INA238_REG_DIETEMP 0x06U
#define INA238_REG_CURRENT 0x07U
#define INA238_REG_POWER 0x08U
#define INA238_REG_DIAG_ALRT 0x0BU
#define INA238_REG_SOVL 0x0CU
#define INA238_REG_SUVL 0x0DU
#define INA238_REG_BOVL 0x0EU
#define INA238_REG_BUVL 0x0FU
#define INA238_REG_TEMP_LIMIT 0x10U
#define INA238_REG_PWR_LIMIT 0x11U
#define INA238_REG_MANUFACTURER_ID 0x3EU
#define INA238_REG_DEVICE_ID 0x3FU

#ifndef INA238_I2C_TIMEOUT_MS
#define INA238_I2C_TIMEOUT_MS 100U
#endif
/* Bounded reset polling; each I2C transfer has its own timeout. */
#define INA238_RESET_POLL_ATTEMPTS 10U
#define INA238_CONFIG_RESET 0x8000U
#define INA238_CONFIG_ADCRANGE 0x0010U
#define INA238_DIAG_ALATCH 0x8000U
#define INA238_DIAG_CNVR 0x4000U
#define INA238_DIAG_SLOWALERT 0x2000U
#define INA238_DIAG_APOL 0x1000U
#define INA238_DIAG_MATHOF 0x0200U
#define INA238_DIAG_TMPOL 0x0080U
#define INA238_DIAG_SHNTOL 0x0040U
#define INA238_DIAG_SHNTUL 0x0020U
#define INA238_DIAG_BUSOL 0x0010U
#define INA238_DIAG_BUSUL 0x0008U
#define INA238_DIAG_POL 0x0004U
#define INA238_DIAG_CNVRF 0x0002U
#define INA238_DIAG_MEMSTAT 0x0001U

/** @brief Driver operation result. Fault flags are returned separately by GetAlertStatus. */
typedef enum
{
    INA238_OK = 0,
    INA238_ERROR_PARAM,
    INA238_ERROR_I2C,
    INA238_ERROR_TIMEOUT,
    INA238_ERROR_NOT_FOUND,
    INA238_ERROR_OVERFLOW,  /**< Application may use this for a reported MATHOF flag. */
    INA238_ERROR_MEMORY
} INA238_Status_t;

/** @brief CONFIG.ADCRANGE selection for the differential shunt input. */
typedef enum
{
    INA238_SHUNT_RANGE_163_84_MV = 0,
    INA238_SHUNT_RANGE_40_96_MV
} INA238_ShuntRange_t;

/** @brief ADC sample count, encoded as the ADC_CONFIG.AVG field. */
typedef enum
{
    INA238_AVERAGES_1 = 0, INA238_AVERAGES_4, INA238_AVERAGES_16,
    INA238_AVERAGES_64, INA238_AVERAGES_128, INA238_AVERAGES_256,
    INA238_AVERAGES_512, INA238_AVERAGES_1024
} INA238_Averaging_t;

/** @brief Conversion time for one channel, encoded as a three-bit ADC_CONFIG field. */
typedef enum
{
    INA238_CONVERSION_TIME_50_US = 0, INA238_CONVERSION_TIME_84_US,
    INA238_CONVERSION_TIME_150_US, INA238_CONVERSION_TIME_280_US,
    INA238_CONVERSION_TIME_540_US, INA238_CONVERSION_TIME_1052_US,
    INA238_CONVERSION_TIME_2074_US, INA238_CONVERSION_TIME_4120_US
} INA238_ConversionTime_t;

/** @brief ADC_CONFIG.MODE values, including both hardware Shutdown encodings. */
typedef enum
{
    INA238_MODE_SHUTDOWN = 0,
    INA238_MODE_BUS_TRIGGERED,
    INA238_MODE_SHUNT_TRIGGERED,
    INA238_MODE_SHUNT_BUS_TRIGGERED,
    INA238_MODE_TEMPERATURE_TRIGGERED,
    INA238_MODE_BUS_TEMPERATURE_TRIGGERED,
    INA238_MODE_SHUNT_TEMPERATURE_TRIGGERED,
    INA238_MODE_SHUNT_BUS_TEMPERATURE_TRIGGERED,
    INA238_MODE_SHUTDOWN_ALT,
    INA238_MODE_BUS_CONTINUOUS,
    INA238_MODE_SHUNT_CONTINUOUS,
    INA238_MODE_SHUNT_BUS_CONTINUOUS,
    INA238_MODE_TEMPERATURE_CONTINUOUS,
    INA238_MODE_BUS_TEMPERATURE_CONTINUOUS,
    INA238_MODE_SHUNT_TEMPERATURE_CONTINUOUS,
    INA238_MODE_SHUNT_BUS_TEMPERATURE_CONTINUOUS
} INA238_Mode_t;

/* The selector changes one threshold; all six comparators remain active. */
/** @brief Independent threshold register selected by SetAlertLimit. */
typedef enum
{
    INA238_ALERT_SHUNT_OVER = 0,
    INA238_ALERT_SHUNT_UNDER,
    INA238_ALERT_BUS_OVER,
    INA238_ALERT_BUS_UNDER,
    INA238_ALERT_TEMPERATURE_OVER,
    INA238_ALERT_POWER_OVER
} INA238_AlertFunction_t;

/** @brief Converted results. Signed shunt voltage and current support reverse current. */
typedef struct
{
    float bus_voltage_mV;      /**< Nonnegative VBUS-to-GND voltage, in mV. */
    float shunt_voltage_uV;    /**< Signed IN+ minus IN- voltage, in uV. */
    float current_mA;          /**< Signed current, in mA. */
    float power_mW;            /**< Unsigned POWER result converted to mW. */
    float temperature_C;       /**< Internal die temperature, not ambient. */
} INA238_Data_t;

/** @brief Snapshot of hardware DIAG_ALRT flags; reading acknowledges latched events. */
typedef struct
{
    bool shunt_over;           /**< SHNTOL: shunt voltage exceeds SOVL. */
    bool shunt_under;          /**< SHNTUL: shunt voltage is below SUVL. */
    bool bus_over;             /**< BUSOL: bus voltage exceeds BOVL. */
    bool bus_under;            /**< BUSUL: bus voltage is below BUVL. */
    bool temperature_over;     /**< TMPOL: die temperature exceeds TEMP_LIMIT. */
    bool power_over;           /**< POL: power exceeds PWR_LIMIT. */
    bool conversion_ready;     /**< CNVRF: selected conversions and averaging completed. */
    bool overflow;             /**< MATHOF: current and power may be invalid. */
    bool memory_ok;            /**< MEMSTAT: true means trim-memory checksum is valid. */
} INA238_AlertStatus_t;

/** @brief Per-device interface, scaling and configuration state.
 * Do not modify fields after initialization or change registers behind the
 * driver. Use one handle for each physical device, even on different buses.
 */
typedef struct
{
    I2C_HandleTypeDef *hi2c;    /**< HAL peripheral used by this device. */
    float current_lsb_A;       /**< Effective current LSB after integer calibration, in A. */
    float shunt_lsb_uV;        /**< Selected shunt step: 5 or 1.25 uV. */
    uint16_t configuration;    /**< Cached CONFIG: range and initial conversion delay. */
    uint16_t adc_configuration; /**< Cached ADC_CONFIG, also used to repeat triggers. */
    uint8_t address;            /**< Unshifted 7-bit address, 0x40 through 0x4F. */
    bool initialized;          /**< True after successful Init; false after reset/deinit/write failure. */
} INA238_Handle_t;

/**
 * @brief Verify, reset, calibrate and start one INA238.
 * @param dev Per-device handle; receives state after validation succeeds.
 * @param hi2c Initialized STM32 HAL I2C peripheral.
 * @param address Unshifted 7-bit address, 0x40 through 0x4F.
 * @param shunt_ohm Physical shunt resistance, finite and positive, in ohms.
 * @param max_current_A Maximum expected current magnitude, finite and positive, in A.
 * @param range Differential shunt input range; determines voltage step and CAL factor.
 * @return OK, PARAM, I2C, TIMEOUT, NOT_FOUND or MEMORY driver status.
 * @details Defaults: continuous bus, shunt and die temperature, AVG=16,
 * 1052 us per channel, no conversion delay, hardware-default alert thresholds.
 * Checks max_current_A * shunt_ohm against the positive ADC endpoint, then
 * computes integer SHUNT_CAL and matching float scaling. This is calibration,
 * not an overcurrent limit. Configure a threshold separately when needed.
 * Invalid parameters leave hardware and handle unchanged. Once I2C starts,
 * any failure leaves initialized false. A range change requires a new Init,
 * which resets the device, including alert settings. Init does not wait for
 * the first completed measurement; allow about 50.5 ms at default settings.
 */
INA238_Status_t INA238_Init(INA238_Handle_t *dev, I2C_HandleTypeDef *hi2c, uint8_t address, float shunt_ohm, float max_current_A, INA238_ShuntRange_t range);

/**
 * @brief Issue a software reset and invalidate initialization.
 * @param dev Handle with a valid I2C peripheral and 7-bit address.
 * @return OK, PARAM, I2C or TIMEOUT driver status.
 * @details Polls the self-clearing RST bit up to RESET_POLL_ATTEMPTS times.
 * Hardware defaults include continuous conversion and SHUNT_CAL=0x1000;
 * reset does not put the sensor into Shutdown. Call Init before reading.
 */
INA238_Status_t INA238_Reset(INA238_Handle_t *dev);

/**
 * @brief Set averaging, individual channel timings and ADC mode.
 * @param dev Initialized device handle.
 * @param averaging Number of averaged samples for all enabled channels.
 * @param bus_time Conversion time for bus voltage.
 * @param shunt_time Conversion time for shunt voltage.
 * @param temperature_time Conversion time for die temperature.
 * @param mode Selected channels and continuous, triggered or Shutdown mode.
 * @return OK, PARAM, I2C or TIMEOUT driver status.
 * @details A triggered mode starts a sequence immediately. Writing an active
 * mode restarts conversions and clears CNVRF. Disabled channels retain old
 * results. For a new current and power pair, enable both shunt and bus.
 */
INA238_Status_t INA238_Configure(INA238_Handle_t *dev, INA238_Averaging_t averaging, INA238_ConversionTime_t bus_time, INA238_ConversionTime_t shunt_time, INA238_ConversionTime_t temperature_time, INA238_Mode_t mode);

/**
 * @brief Change ADC mode while preserving averaging and channel timings.
 * @param dev Initialized device handle.
 * @param mode Hardware ADC_CONFIG.MODE value.
 * @return OK, PARAM, I2C or TIMEOUT driver status.
 * @details Selecting a triggered mode starts a sequence. Shutdown retains
 * calibration and the initialized handle; use SetMode to resume measurements.
 */
INA238_Status_t INA238_SetMode(INA238_Handle_t *dev, INA238_Mode_t mode);

/**
 * @brief Request hardware Shutdown and invalidate the handle.
 * @param dev Initialized device handle.
 * @return OK, PARAM, I2C or TIMEOUT driver status.
 * @details Performs one ADC_CONFIG write, preserving timing, thresholds and
 * latched ALERT flags. Does not read DIAG_ALRT, acknowledge ALERT or reset
 * the device. Call Init before using it again. No HAL peripheral is deinitialized.
 */
INA238_Status_t INA238_DeInit(INA238_Handle_t *dev);

/**
 * @brief Repeat a sequence in the configured triggered mode.
 * @param dev Initialized handle whose cached mode is one of the seven triggered modes.
 * @return OK, PARAM if not in a triggered mode, I2C or TIMEOUT driver status.
 * @details Rewrites ADC_CONFIG, starting conversions and clearing old CNVRF.
 */
INA238_Status_t INA238_Trigger(INA238_Handle_t *dev);

/**
 * @brief Set the initial conversion delay without changing the shunt range.
 * @param dev Initialized device handle.
 * @param delay_ms Even delay from 0 through 510 ms; odd values are rejected.
 * @return OK, PARAM, I2C or TIMEOUT driver status.
 * @details Updates CONFIG.CONVDLY in 2 ms steps. This is a sensor setting,
 * not an MCU delay: the driver does not call HAL_Delay.
 */
INA238_Status_t INA238_SetConversionDelay_ms(INA238_Handle_t *dev, uint16_t delay_ms);

/**
 * @brief Read and convert all five measurement registers.
 * @param dev Initialized device handle.
 * @param data Output values in mV, uV, mA, mW and degrees C.
 * @return OK, PARAM, I2C or TIMEOUT driver status; no diagnostic fault check.
 * @details Reads VBUS, VSHUNT, CURRENT, 24-bit POWER and DIETEMP once each.
 * Output remains unchanged if any transfer fails. DIAG_ALRT is not read,
 * so this call neither acknowledges ALERT nor clears conversion-ready.
 * Continuous reads are not an atomic snapshot and may span adjacent cycles.
 * Inactive channels retain old data. Use GetAlertStatus to inspect overflow
 * and memory validity; use triggered mode for a completed, stable sequence.
 */
INA238_Status_t INA238_Read(INA238_Handle_t *dev, INA238_Data_t *data);

/**
 * @brief Set the four writable DIAG_ALRT control bits.
 * @param dev Initialized device handle.
 * @param conversion_ready Also assert ALERT when a conversion sequence completes.
 * @param active_high Invert polarity; the pin remains an open-drain output.
 * @param latch Hold threshold events until DIAG_ALRT is read or written.
 * @param averaged Compare thresholds with averaged rather than individual ADC results.
 * @return OK, PARAM, I2C or TIMEOUT driver status.
 * @details All six threshold comparators remain active; these booleans do
 * not enable individual threshold sources. This write may clear latched
 * flags. Read GetAlertStatus first if existing events must be captured.
 */
INA238_Status_t INA238_ConfigureAlert(INA238_Handle_t *dev, bool conversion_ready, bool active_high, bool latch, bool averaged);

/**
 * @brief Set one of the six independent hardware thresholds.
 * @param dev Initialized device handle.
 * @param function Threshold register to update; other limits remain unchanged.
 * @param limit Threshold in uV (shunt), mV (bus), degrees C or mW (power).
 * @return OK, PARAM for nonfinite/out-of-register-range values, I2C or TIMEOUT.
 * @details Quantizes to nearest code, ties away from zero. Supported raw
 * codes: shunt -32768..32767, bus 0..32767, temperature -2048..2047 and power
 * 0..65535. Limits follow register encodings, not recommended operating
 * temperatures/voltages. Temperature codes occupy bits 15:4; PWR_LIMIT has
 * a step of 256 * Power_LSB. Keep each lower threshold below its upper one.
 */
INA238_Status_t INA238_SetAlertLimit(INA238_Handle_t *dev, INA238_AlertFunction_t function, float limit);

/**
 * @brief Read one snapshot of the hardware diagnostic and alert flags.
 * @param dev Initialized device handle.
 * @param status Output snapshot; unchanged after an I2C failure.
 * @return OK, PARAM, I2C or TIMEOUT. Fault flags themselves do not change the return code.
 * @details Reads DIAG_ALRT once, acknowledging latched ALERT events and
 * clearing conversion-ready according to hardware semantics. No software
 * event queue is maintained. MATHOF clears on a new conversion, not a read.
 * Inspect overflow and memory_ok before accepting current/power as valid.
 * All driver operations are blocking and require application-side bus
 * synchronization. Do not call them from an interrupt handler.
 */
INA238_Status_t INA238_GetAlertStatus(INA238_Handle_t *dev, INA238_AlertStatus_t *status);

#ifdef __cplusplus
}
#endif
#endif /* INA238_H */
