#include "../inc/gpioRaspberryPi.h"

using utils::GpioDirection;
using utils::GpioRaspberryPi;
using utils::GpioValue;

int main()
{
    GpioRaspberryPi gpio_port20(20);
    GpioRaspberryPi gpio_port21(21);
    gpio_port20.set_direction(GpioDirection::OUTPUT);
    gpio_port21.set_direction(GpioDirection::OUTPUT);
    while (1)
    {
        gpio_port20.set_value(GpioValue::HIGH);
        usleep(1000000);
        gpio_port20.set_value(GpioValue::LOW);
        usleep(1000000);
        gpio_port21.set_value(GpioValue::HIGH);
        usleep(1000000);
        gpio_port21.set_value(GpioValue::LOW);
        usleep(1000000);
    }
    return 0;
}
