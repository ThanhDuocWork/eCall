#include "../inc/LedHandle.h"

using utils::GpioDirection;
using utils::LedHandle;
using utils::LedPatternId;

int main()
{
    LedHandle led_pattern(23, GpioDirection::OUTPUT, 10000);

    led_pattern.play_led_pattern(LedPatternId::LED_PATTERN_UI_00_01);

    std::this_thread::sleep_for(std::chrono::seconds(5));

    led_pattern.play_led_pattern(LedPatternId::LED_PATTERN_UI_00_02);

    std::this_thread::sleep_for(std::chrono::seconds(15));

    led_pattern.stop();

    while (1)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    return 0;
}
