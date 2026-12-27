#include "Button.h"

#include "Logger.h"

namespace
{
const char* const kLogTag = "Button";
}

namespace utils
{

static const int64_t kPollIntervalMs = 100;

Button::Button(int64_t pin_button, int64_t time_short, int64_t time_long, int64_t time_stuck)
    : handle_active_(false), time_short_press_(time_short), time_long_press_(time_long), time_stuck_press_(time_stuck),
      pull_control_(GpioValue::LOW), gpio_(pin_button)
{
    if (!gpio_.set_direction(GpioDirection::INPUT))
    {
        printLog_E("Button pin %d direction not configured", static_cast<int>(pin_button));
    }
}

Button::~Button()
{
    stop_handle();
    gpio_.unexport_gpio();
}

void Button::start_handle()
{
    if (!handle_active_)
    {
        handle_active_ = true;
        event_thread_ = std::thread([this]() { poll_loop(); });
    }
}

void Button::poll_loop()
{
    PressState state = PressState();
    while (handle_active_)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(kPollIntervalMs));
        update_press_state(gpio_.get_value(), state);
        raise_timed_events(state);
    }
}

void Button::update_press_state(GpioValue value, PressState& state)
{
    bool pressed = (value == pull_control_);
    if (pressed && !state.is_first_press)
    {
        state.start_press = std::chrono::steady_clock::now();
        press();
        state.is_first_press = true;
    }
    else if (pressed && state.is_first_press)
    {
        state.continue_press = std::chrono::steady_clock::now();
    }
    else if (!pressed && state.is_first_press)
    {
        release();
        state.start_press = std::chrono::steady_clock::now();
        state.is_first_press = false;
        state.short_press_done = false;
        state.long_press_done = false;
        state.stuck_press_done = false;
    }
}

void Button::raise_timed_events(PressState& state)
{
    auto elapsed =
        std::chrono::duration_cast<std::chrono::milliseconds>(state.continue_press - state.start_press).count();
    if (elapsed >= time_short_press_ && !state.short_press_done)
    {
        short_press();
        state.short_press_done = true;
    }
    else if (elapsed >= time_long_press_ && !state.long_press_done)
    {
        long_press();
        state.long_press_done = true;
    }
    else if (elapsed >= time_stuck_press_ && !state.stuck_press_done)
    {
        stuck();
        state.stuck_press_done = true;
    }
}

void Button::stop_handle()
{
    handle_active_ = false;
    if (!event_thread_.joinable())
    {
        return;
    }
    if (event_thread_.get_id() == std::this_thread::get_id())
    {
        event_thread_.detach();
        return;
    }
    event_thread_.join();
}

bool Button::pull_up_down_control(GpioValue pull_control)
{
    pull_control_ = pull_control;
    return pull_control;
}

void Button::press()
{
    printLog_I("Press Event");
}

void Button::release()
{
    printLog_I("Release Event");
}

void Button::short_press()
{
    printLog_I("Short Press Event");
}

void Button::long_press()
{
    printLog_I("Long Press Event");
}

void Button::stuck()
{
    printLog_I("Stuck Event");
}

}
