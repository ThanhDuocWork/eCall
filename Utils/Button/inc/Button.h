#ifndef BUTTON_H
#define BUTTON_H

#include <iostream>
#include <chrono>
#include <thread>
#include <atomic>
#include "gpioRaspberryPi.h"

namespace utils
{

const int64_t kDefaultShortPressMs = 200;
const int64_t kDefaultLongPressMs = 2000;
const int64_t kDefaultStuckPressMs = 5000;

class Button
{
private:
    struct PressState
    {
        std::chrono::steady_clock::time_point start_press;
        std::chrono::steady_clock::time_point continue_press;
        bool is_first_press;
        bool short_press_done;
        bool long_press_done;
        bool stuck_press_done;
    };

    std::atomic<bool> handle_active_;
    int64_t time_short_press_;
    int64_t time_long_press_;
    int64_t time_stuck_press_;
    GpioValue pull_control_;
    GpioRaspberryPi gpio_;
    std::thread event_thread_;

    // Poll the pin until stop_handle() and raise the press events
    void poll_loop();
    // Update the press state from one pin sample and raise press or release
    void update_press_state(GpioValue value, PressState& state);
    // Raise the short, long or stuck event once the hold time passes its threshold
    void raise_timed_events(PressState& state);

public:
    Button() = delete;
    // Configure the button pin as an input with the short, long and stuck press times in milliseconds
    Button(int64_t pin_button, int64_t time_short = kDefaultShortPressMs, int64_t time_long = kDefaultLongPressMs,
           int64_t time_stuck = kDefaultStuckPressMs);
    // Stop and join the polling thread, then unexport the button pin; a derived class should call stop_handle() in its own destructor
    virtual ~Button();
    // Start the polling thread when it is not running
    void start_handle();
    // Stop the polling thread and join it, or detach it when called from the polling thread itself
    void stop_handle();
    // Set the pin level that means pressed, returns that level as a bool
    bool pull_up_down_control(GpioValue pull_control = GpioValue::LOW);

protected:
    // Called when the button is pressed
    virtual void press();
    // Called when the button is released
    virtual void release();
    // Called once when the hold time reaches the short press time
    virtual void short_press();
    // Called once when the hold time reaches the long press time
    virtual void long_press();
    // Called once when the hold time reaches the stuck press time
    virtual void stuck();
};

}

#endif
