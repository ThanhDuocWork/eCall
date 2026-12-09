#ifndef LED_HANDLER
#define LED_HANDLER

#include <functional>
#include <chrono>
#include <thread>
#include <vector>
#include <iostream>
#include <memory>

#include "TimerHandler.h"
#include "gpioRaspberryPi.h"

namespace utils
{

enum LedPatternId
{
    LED_PATTERN_UI_00_01,
    LED_PATTERN_UI_00_02
};

struct LedPattern
{
    LedPatternId id;
    uint64_t time_low_ms;
    uint64_t time_high_ms;

    // Create a pattern with its low and high times in milliseconds
    LedPattern(LedPatternId pattern_id, uint64_t time_low = 0, uint64_t time_high = 0)
        : id(pattern_id), time_low_ms(time_low), time_high_ms(time_high)
    {
    }
};

class LedHandle
{
public:
    LedHandle() = delete;
    // Configure the pin direction and the timers for the active duration and the blink or read times in milliseconds
    LedHandle(uint8_t pin, GpioDirection hmi_direction, uint64_t duration, bool forever = false, uint64_t time_low = 0,
              uint64_t time_high = 0, uint64_t time_getting = 0);
    // Stop the timers and unexport the pin
    ~LedHandle();
    // Restart the toggle timer and the duration timer
    void start();
    // Stop the toggle timer and the duration timer
    void stop();
    // Set the blink low and high times of an output pin, false for an input pin
    bool config_blink(uint64_t time_low, uint64_t time_high);
    // Set the read period of an input pin, false for an output pin
    bool config_getting(uint64_t time_getting);
    // Read the pin value
    GpioValue digital_read();
    // Stop, configure the blink times of pattern_id and start again
    void play_led_pattern(LedPatternId pattern_id);

private:
    uint8_t pin_;
    bool state_;
    bool forever_;
    uint64_t duration_;
    uint64_t time_high_;
    uint64_t time_low_;
    uint64_t time_getting_;
    uint64_t interval_;
    GpioRaspberryPi gpio_;
    GpioDirection hmi_direction_;
    std::unique_ptr<TimerHandler> timer_;
    std::unique_ptr<TimerHandler> timer_duration_;

    // Return the first toggle period: the blink low time, the read period, or the duration when neither is set
    uint64_t initial_interval() const;
    // Keep or stop both timers when the duration timer expires, depending on forever_
    void pause();
    // Flip the state, then read the input pin or write the output pin and pick the next period
    void toggle_value();
    // Write HIGH or LOW to the output pin
    void digital_write(bool state);
};

}

#endif
