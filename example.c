/*
 * Minimal two-device INA238 continuous-mode example for STM32 HAL.
 * Call INA238_ExampleInit() after MX_I2C2_Init(), then call
 * INA238_ExampleProcess() periodically from the main loop, e.g. every 100 ms.
 * Both modules use R015 (0.015 ohm) shunts and a 9 A expected current limit.
 * This measurement-only example does not read or acknowledge DIAG_ALRT.
 */

#include "main.h"
#include "ina238.h"

extern I2C_HandleTypeDef hi2c2;

INA238_Handle_t ina238_example_devices[2];
volatile INA238_Data_t ina238_example_data[2];
volatile INA238_Status_t ina238_example_status[2];

/** @brief Initialize modules at 7-bit addresses 0x40 and 0x41 independently. */
void INA238_ExampleInit(void)
{
    const uint8_t addresses[2] = {INA238_ADDR_GND_GND, INA238_ADDR_GND_VS};

    for (unsigned int i = 0U; i < 2U; ++i)
    {
        ina238_example_status[i] = INA238_Init(&ina238_example_devices[i],
            &hi2c2, addresses[i], 0.015f, 9.0f, INA238_SHUNT_RANGE_163_84_MV);
    }
}

/** @brief Read each initialized module and retain results for the debugger. */
void INA238_ExampleProcess(void)
{
    INA238_Data_t sample;

    for (unsigned int i = 0U; i < 2U; ++i)
    {
        /* Keep an initialization error visible while the other module runs. */
        if (!ina238_example_devices[i].initialized)
            continue;

        ina238_example_status[i] = INA238_Read(&ina238_example_devices[i], &sample);
        if (ina238_example_status[i] == INA238_OK)
            ina238_example_data[i] = sample;
    }
}
