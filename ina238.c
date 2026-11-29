/**
 * @file ina238.c
 * @brief INA238 register transport, calibration and engineering-unit conversion.
 * @see https://www.ti.com/lit/ds/symlink/ina238.pdf (SLYS025B).
 *
 * No global device state or dynamic allocation. Register data and bounds use
 * integers; scaling and physical measurements use float. The HAL header can
 * be selected at compile time with INA238_HAL_HEADER instead of main.h.
 */
#ifdef INA238_HAL_HEADER
#include INA238_HAL_HEADER
#else
#include "main.h"
#endif
#include "ina238.h"

#include <float.h>
#include <math.h>
#include <stddef.h>

#define INA238_ADC_DEFAULT 0xFB6AU
#define INA238_CAL_FACTOR 819200000.0f

/** @brief Validate the interface pointer and the INA238 address range. */
static bool INA238_IsHandleValid(const INA238_Handle_t *dev)
{
    return dev != NULL && dev->hi2c != NULL && dev->address >= 0x40U && dev->address <= 0x4FU;
}

/** @brief Require a valid handle that has completed initialization. */
static bool INA238_IsReady(const INA238_Handle_t *dev)
{
    return INA238_IsHandleValid(dev) && dev->initialized;
}

/** @brief Translate HAL communication failures into driver status values. */
static INA238_Status_t INA238_FromHAL(I2C_HandleTypeDef *hi2c, HAL_StatusTypeDef result)
{
    if (result == HAL_OK)
        return INA238_OK;
    /* Some HAL families report a blocking timeout as HAL_ERROR. */
    if (result == HAL_TIMEOUT || (result == HAL_ERROR && (HAL_I2C_GetError(hi2c) & HAL_I2C_ERROR_TIMEOUT) != 0U))
        return INA238_ERROR_TIMEOUT;
    return INA238_ERROR_I2C;
}

/* All transfers use MSB-first byte order. POWER alone requires three bytes. */
/** @brief Read an MSB-first register, using three bytes only for POWER. */
static INA238_Status_t INA238_ReadRaw(INA238_Handle_t *dev, uint8_t reg, uint32_t *value)
{
    uint8_t bytes[3];
    uint16_t size = reg == INA238_REG_POWER ? 3U : 2U;
    INA238_Status_t status = INA238_FromHAL(dev->hi2c, HAL_I2C_Mem_Read(dev->hi2c,
        (uint16_t)(dev->address << 1), reg, I2C_MEMADD_SIZE_8BIT, bytes, size, INA238_I2C_TIMEOUT_MS));
    uint32_t raw;
    if (status != INA238_OK)
        return status;
    raw = ((uint32_t)bytes[0] << 8) | bytes[1];
    if (size == 3U)
        raw = (raw << 8) | bytes[2];
    *value = raw;
    return INA238_OK;
}

/** @brief Write a 16-bit register and invalidate uncertain state after failure. */
static INA238_Status_t INA238_Write16(INA238_Handle_t *dev, uint8_t reg, uint16_t value)
{
    uint8_t bytes[2] = {(uint8_t)(value >> 8), (uint8_t)value};
    INA238_Status_t status = INA238_FromHAL(dev->hi2c, HAL_I2C_Mem_Write(dev->hi2c,
        (uint16_t)(dev->address << 1), reg, I2C_MEMADD_SIZE_8BIT, bytes, 2U, INA238_I2C_TIMEOUT_MS));
    if (status != INA238_OK)
    {
        /* A failed transaction may still have changed hardware registers. */
        dev->initialized = false;
    }
    return status;
}

/* Avoid implementation-defined conversion of an out-of-range uint16_t. */
/** @brief Decode a 16-bit two's-complement value without a signed narrowing cast. */
static int32_t INA238_Signed16(uint32_t raw)
{
    return (raw & 0x8000U) != 0U ? (int32_t)(raw & 0xFFFFU) - 65536 : (int32_t)raw;
}

/** @brief Reset hardware and poll the self-clearing reset bit with bounded attempts. */
INA238_Status_t INA238_Reset(INA238_Handle_t *dev)
{
    INA238_Status_t status;
    uint32_t config;
    unsigned int attempt;
    if (!INA238_IsHandleValid(dev))
        return INA238_ERROR_PARAM;
    /* Reset restores a nonzero default CAL, so old software scaling is invalid. */
    dev->initialized = false;
    status = INA238_Write16(dev, INA238_REG_CONFIG, INA238_CONFIG_RESET);
    if (status != INA238_OK)
        return status;
    for (attempt = 0U; attempt < INA238_RESET_POLL_ATTEMPTS; ++attempt)
    {
        status = INA238_ReadRaw(dev, INA238_REG_CONFIG, &config);
        if (status != INA238_OK)
            return status;
        if ((config & INA238_CONFIG_RESET) == 0U)
        {
            dev->configuration = 0U;
            dev->adc_configuration = 0xFB68U;
            dev->current_lsb_A = 0.0f;
            dev->shunt_lsb_uV = 5.0f;
            return INA238_OK;
        }
    }
    return INA238_ERROR_TIMEOUT;
}

/** @brief Validate physical parameters, verify device identity and apply calibration. */
INA238_Status_t INA238_Init(INA238_Handle_t *dev, I2C_HandleTypeDef *hi2c, uint8_t address,
    float shunt_ohm, float max_current_A, INA238_ShuntRange_t range)
{
    float shunt_voltage, shunt_lsb_V, factor, current_lsb;
    uint32_t code_bound, manufacturer, device, diag;
    uint16_t calibration, configuration;
    INA238_Status_t status;
    HAL_StatusTypeDef hal_status;

    if (dev == NULL || hi2c == NULL || address < 0x40U || address > 0x4FU ||
        (unsigned int)range > 1U || !isfinite(shunt_ohm) || !isfinite(max_current_A) ||
        shunt_ohm <= 0.0f || max_current_A <= 0.0f)
        return INA238_ERROR_PARAM;
    shunt_lsb_V = range == INA238_SHUNT_RANGE_40_96_MV ? 0.00000125f : 0.000005f;
    shunt_voltage = shunt_ohm * max_current_A;
    if (!isfinite(shunt_voltage) || shunt_voltage <= 0.0f || shunt_voltage > 32767.0f * shunt_lsb_V)
        return INA238_ERROR_PARAM;
    /* TI section 7.1.2: CAL = 819.2e6 * Current_LSB * Rshunt;
     * multiply the calibration factor by four when ADCRANGE is one. */
    factor = range == INA238_SHUNT_RANGE_40_96_MV ? INA238_CAL_FACTOR * 4.0f : INA238_CAL_FACTOR;
    /* CURRENT = VSHUNT_code * 4096 / SHUNT_CAL for either ADC range.
     * Bound the requested input by one extra ADC count for quantization and
     * float rounding, then choose CAL using an integer ceiling division. */
    code_bound = (uint32_t)(shunt_voltage / shunt_lsb_V) + 1U;
    if (code_bound > 32767U)
        code_bound = 32767U;
    calibration = (uint16_t)((code_bound * 4096U + 32766U) / 32767U);
    /* Match conversion scaling to the integer actually written to SHUNT_CAL. */
    current_lsb = ((float)calibration / factor) / shunt_ohm;
    /* Keep every public mA/mW conversion finite, including full-scale POWER. */
    if (!isfinite(current_lsb) || current_lsb < FLT_MIN || current_lsb > FLT_MAX / (16777215.0f * 200.0f))
        return INA238_ERROR_PARAM;
    configuration = range == INA238_SHUNT_RANGE_40_96_MV ? INA238_CONFIG_ADCRANGE : 0U;

    *dev = (INA238_Handle_t){0};
    dev->hi2c = hi2c;
    dev->address = address;
    hal_status = HAL_I2C_IsDeviceReady(hi2c, (uint16_t)(address << 1), 3U, INA238_I2C_TIMEOUT_MS);
    status = INA238_FromHAL(hi2c, hal_status);
    if (status != INA238_OK)
    {
        if (hal_status == HAL_BUSY || status == INA238_ERROR_TIMEOUT)
            return status;
        return INA238_ERROR_NOT_FOUND;
    }
    status = INA238_ReadRaw(dev, INA238_REG_MANUFACTURER_ID, &manufacturer);
    if (status != INA238_OK)
        return status;
    status = INA238_ReadRaw(dev, INA238_REG_DEVICE_ID, &device);
    if (status != INA238_OK)
        return status;
    if (manufacturer != 0x5449U || (device & 0xFFF0U) != 0x2380U)
        return INA238_ERROR_NOT_FOUND;
    status = INA238_Reset(dev);
    if (status != INA238_OK)
        return status;
    /* Stop reset-default conversions before applying scale and range. */
    status = INA238_Write16(dev, INA238_REG_ADC_CONFIG, 0U);
    if (status != INA238_OK)
        return status;
    status = INA238_ReadRaw(dev, INA238_REG_DIAG_ALRT, &diag);
    if (status != INA238_OK)
        return status;
    if ((diag & INA238_DIAG_MEMSTAT) == 0U)
        return INA238_ERROR_MEMORY;
    status = INA238_Write16(dev, INA238_REG_CONFIG, configuration);
    if (status != INA238_OK)
        return status;
    status = INA238_Write16(dev, INA238_REG_SHUNT_CAL, calibration);
    if (status != INA238_OK)
        return status;
    status = INA238_Write16(dev, INA238_REG_ADC_CONFIG, INA238_ADC_DEFAULT);
    if (status != INA238_OK)
        return status;
    dev->configuration = configuration;
    dev->adc_configuration = INA238_ADC_DEFAULT;
    dev->current_lsb_A = current_lsb;
    dev->shunt_lsb_uV = range == INA238_SHUNT_RANGE_40_96_MV ? 1.25f : 5.0f;
    dev->initialized = true;
    return INA238_OK;
}

/** @brief Pack all ADC_CONFIG fields and commit the cache only after success. */
INA238_Status_t INA238_Configure(INA238_Handle_t *dev, INA238_Averaging_t averaging,
    INA238_ConversionTime_t bus_time, INA238_ConversionTime_t shunt_time,
    INA238_ConversionTime_t temperature_time, INA238_Mode_t mode)
{
    uint16_t value;
    INA238_Status_t status;
    if (!INA238_IsReady(dev) || (unsigned int)averaging > 7U || (unsigned int)bus_time > 7U ||
        (unsigned int)shunt_time > 7U || (unsigned int)temperature_time > 7U || (unsigned int)mode > 15U)
        return INA238_ERROR_PARAM;
    value = (uint16_t)(((uint32_t)mode << 12) | ((uint32_t)bus_time << 9) |
        ((uint32_t)shunt_time << 6) | ((uint32_t)temperature_time << 3) | (uint32_t)averaging);
    status = INA238_Write16(dev, INA238_REG_ADC_CONFIG, value);
    if (status == INA238_OK)
        dev->adc_configuration = value;
    return status;
}

/** @brief Replace only ADC_CONFIG.MODE and keep channel settings unchanged. */
INA238_Status_t INA238_SetMode(INA238_Handle_t *dev, INA238_Mode_t mode)
{
    uint16_t value;
    INA238_Status_t status;
    if (!INA238_IsReady(dev) || (unsigned int)mode > 15U)
        return INA238_ERROR_PARAM;
    value = (dev->adc_configuration & 0x0FFFU) | (uint16_t)((uint32_t)mode << 12);
    status = INA238_Write16(dev, INA238_REG_ADC_CONFIG, value);
    if (status == INA238_OK)
        dev->adc_configuration = value;
    return status;
}

/** @brief Request Shutdown and release the initialized software state. */
INA238_Status_t INA238_DeInit(INA238_Handle_t *dev)
{
    INA238_Status_t status = INA238_SetMode(dev, INA238_MODE_SHUTDOWN);
    if (status == INA238_OK)
        dev->initialized = false;
    return status;
}

/** @brief Rewrite the cached triggered configuration to start a new sequence. */
INA238_Status_t INA238_Trigger(INA238_Handle_t *dev)
{
    uint16_t mode;
    if (!INA238_IsReady(dev))
        return INA238_ERROR_PARAM;
    mode = dev->adc_configuration >> 12;
    if (mode < 1U || mode > 7U)
        return INA238_ERROR_PARAM;
    return INA238_Write16(dev, INA238_REG_ADC_CONFIG, dev->adc_configuration);
}

/** @brief Encode the initial conversion delay in CONFIG.CONVDLY. */
INA238_Status_t INA238_SetConversionDelay_ms(INA238_Handle_t *dev, uint16_t delay_ms)
{
    uint16_t value;
    INA238_Status_t status;
    if (!INA238_IsReady(dev) || delay_ms > 510U || (delay_ms & 1U) != 0U)
        return INA238_ERROR_PARAM;
    value = (dev->configuration & INA238_CONFIG_ADCRANGE) | (uint16_t)((delay_ms / 2U) << 6);
    status = INA238_Write16(dev, INA238_REG_CONFIG, value);
    if (status == INA238_OK)
        dev->configuration = value;
    return status;
}

/** @brief Write ALATCH, CNVR, SLOWALERT and APOL without hidden status reads. */
INA238_Status_t INA238_ConfigureAlert(INA238_Handle_t *dev, bool conversion_ready, bool active_high, bool latch, bool averaged)
{
    uint16_t value = 0U;
    if (!INA238_IsReady(dev))
        return INA238_ERROR_PARAM;
    if (conversion_ready) value |= INA238_DIAG_CNVR;
    if (active_high) value |= INA238_DIAG_APOL;
    if (latch) value |= INA238_DIAG_ALATCH;
    if (averaged) value |= INA238_DIAG_SLOWALERT;
    return INA238_Write16(dev, INA238_REG_DIAG_ALRT, value);
}

/** @brief Convert a physical threshold to its specific INA238 register encoding. */
INA238_Status_t INA238_SetAlertLimit(INA238_Handle_t *dev, INA238_AlertFunction_t function, float limit)
{
    static const uint8_t registers[] = {INA238_REG_SOVL, INA238_REG_SUVL, INA238_REG_BOVL,
        INA238_REG_BUVL, INA238_REG_TEMP_LIMIT, INA238_REG_PWR_LIMIT};
    float step, code;
    int32_t minimum = 0, maximum = 32767;
    int32_t signed_code;
    uint16_t value;
    if (!INA238_IsReady(dev) || (unsigned int)function > 5U || !isfinite(limit))
        return INA238_ERROR_PARAM;
    if (function == INA238_ALERT_SHUNT_OVER || function == INA238_ALERT_SHUNT_UNDER)
    {
        step = dev->shunt_lsb_uV;
        minimum = -32768;
    }
    else if (function == INA238_ALERT_BUS_OVER || function == INA238_ALERT_BUS_UNDER)
        step = 3.125f;
    else if (function == INA238_ALERT_TEMPERATURE_OVER)
    {
        step = 0.125f;
        minimum = -2048;
        maximum = 2047;
    }
    else
    {
        step = dev->current_lsb_A * 51200.0f;
        maximum = 65535;
    }
    /* Divide before testing limits so large but finite inputs remain safe. */
    code = limit / step;
    if (!isfinite(code) || code < (float)minimum || code > (float)maximum)
        return INA238_ERROR_PARAM;
    signed_code = (int32_t)roundf(code);
    if (function == INA238_ALERT_TEMPERATURE_OVER)
        signed_code *= 16;
    value = (uint16_t)signed_code;
    return INA238_Write16(dev, registers[(unsigned int)function], value);
}

/** @brief Decode a single DIAG_ALRT read, including its hardware acknowledgement. */
INA238_Status_t INA238_GetAlertStatus(INA238_Handle_t *dev, INA238_AlertStatus_t *status_out)
{
    uint32_t raw;
    INA238_AlertStatus_t result;
    INA238_Status_t status;
    if (!INA238_IsReady(dev) || status_out == NULL)
        return INA238_ERROR_PARAM;
    status = INA238_ReadRaw(dev, INA238_REG_DIAG_ALRT, &raw);
    if (status != INA238_OK)
        return status;
    result.shunt_over = (raw & INA238_DIAG_SHNTOL) != 0U;
    result.shunt_under = (raw & INA238_DIAG_SHNTUL) != 0U;
    result.bus_over = (raw & INA238_DIAG_BUSOL) != 0U;
    result.bus_under = (raw & INA238_DIAG_BUSUL) != 0U;
    result.temperature_over = (raw & INA238_DIAG_TMPOL) != 0U;
    result.power_over = (raw & INA238_DIAG_POL) != 0U;
    result.conversion_ready = (raw & INA238_DIAG_CNVRF) != 0U;
    result.overflow = (raw & INA238_DIAG_MATHOF) != 0U;
    result.memory_ok = (raw & INA238_DIAG_MEMSTAT) != 0U;
    *status_out = result;
    return INA238_OK;
}

/** @brief Convert five register reads and publish only a complete result. */
INA238_Status_t INA238_Read(INA238_Handle_t *dev, INA238_Data_t *data)
{
    uint32_t bus, shunt, current, power, temperature;
    INA238_Data_t result;
    INA238_Status_t status;
    if (!INA238_IsReady(dev) || data == NULL)
        return INA238_ERROR_PARAM;
    status = INA238_ReadRaw(dev, INA238_REG_VBUS, &bus);
    if (status != INA238_OK) return status;
    status = INA238_ReadRaw(dev, INA238_REG_VSHUNT, &shunt);
    if (status != INA238_OK) return status;
    status = INA238_ReadRaw(dev, INA238_REG_CURRENT, &current);
    if (status != INA238_OK) return status;
    status = INA238_ReadRaw(dev, INA238_REG_POWER, &power);
    if (status != INA238_OK) return status;
    status = INA238_ReadRaw(dev, INA238_REG_DIETEMP, &temperature);
    if (status != INA238_OK) return status;
    result.bus_voltage_mV = (float)bus * 3.125f;
    result.shunt_voltage_uV = (float)INA238_Signed16(shunt) * dev->shunt_lsb_uV;
    result.current_mA = (float)INA238_Signed16(current) * (dev->current_lsb_A * 1000.0f);
    /* Power_LSB = 0.2 * Current_LSB; multiplication by 1000 gives mW. */
    result.power_mW = (float)power * (dev->current_lsb_A * 200.0f);
    /* DIETEMP is signed 12-bit data in bits 15:4, with a 0.125 C step. */
    result.temperature_C = (float)INA238_Signed16(temperature & 0xFFF0U) * (0.125f / 16.0f);
    *data = result;
    return INA238_OK;
}
