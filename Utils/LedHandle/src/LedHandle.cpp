#include "LedHandle.h"

#include "Logger.h"

namespace
{
const char* const kLogTag = "LedHandle";
}

namespace utils
{

static const LedPattern kLedPatterns[] = {
    LedPattern(LED_PATTERN_UI_00_01, 500, 500),
    LedPattern(LED_PATTERN_UI_00_02, 1000, 1000),
};

LedHandle::LedHandle(uint8_t pin, GpioDirection hmi_direction, uint64_t duration, bool forever, uint64_t time_low,
                     uint64_t time_high, uint64_t time_getting)
    : pin_(pin), state_(false), forever_(forever), duration_(duration), time_high_(time_high), time_low_(time_low),
      time_getting_(time_getting), interval_(duration), gpio_(pin), hmi_direction_(hmi_direction)
{
    interval_ = initial_interval();
    timer_ = std::unique_ptr<TimerHandler>(new TimerHandler([this]() { toggle_value(); }, interval_));
    timer_duration_ = std::unique_ptr<TimerHandler>(new TimerHandler([this]() { pause(); }, duration_));
    if (!gpio_.set_direction(hmi_direction_))
    {
        printLog_E("LED pin %d direction not configured", static_cast<int>(pin_));
    }
}

LedHandle::~LedHandle()
{
    stop();
    gpio_.unexport_gpio();
}

uint64_t LedHandle::initial_interval() const
{
    bool blink_configured = (time_low_ != 0) && (time_high_ != 0);
    if ((hmi_direction_ == GpioDirection::OUTPUT) && blink_configured)
    {
        return time_low_;
    }
    if ((hmi_direction_ == GpioDirection::INPUT) && (time_getting_ != 0))
    {
        return time_getting_;
    }
    return duration_;
}

void LedHandle::start()
{
    printLog_D("LED pin %d start, duration %llu ms", static_cast<int>(pin_),
               static_cast<unsigned long long>(duration_));
    timer_->stop();
    timer_duration_->stop();

    timer_->set_duration(interval_);
    timer_->start();

    timer_duration_->set_duration(duration_);
    timer_duration_->start();
}

void LedHandle::pause()
{
    timer_->set_active(forever_);
    timer_duration_->set_active(forever_);
}

void LedHandle::stop()
{
    printLog_D("LED pin %d stop", static_cast<int>(pin_));
    timer_->stop();
    timer_duration_->stop();
}

void LedHandle::toggle_value()
{
    state_ = !state_;
    if (hmi_direction_ == GpioDirection::INPUT)
    {
        digital_read();
    }
    else if (hmi_direction_ == GpioDirection::OUTPUT)
    {
        if ((time_high_ != 0) && (time_low_ != 0))
        {
            interval_ = state_ ? time_high_ : time_low_;
        }
        else
        {
            interval_ = duration_;
        }
        timer_->set_duration(interval_);
        digital_write(state_);
    }
}

GpioValue LedHandle::digital_read()
{
    return gpio_.get_value();
}

void LedHandle::digital_write(bool state)
{
    gpio_.set_value(state ? GpioValue::HIGH : GpioValue::LOW);
}

bool LedHandle::config_getting(uint64_t time_getting)
{
    if (hmi_direction_ == GpioDirection::OUTPUT)
    {
        printLog_E("Pin %d is an OUTPUT, it cannot read values", static_cast<int>(pin_));
        return false;
    }
    if (hmi_direction_ != GpioDirection::INPUT)
    {
        printLog_E("Pin %d direction is neither INPUT nor OUTPUT", static_cast<int>(pin_));
        return false;
    }
    time_getting_ = time_getting;
    interval_ = time_getting;
    return true;
}

bool LedHandle::config_blink(uint64_t time_low, uint64_t time_high)
{
    if (hmi_direction_ == GpioDirection::INPUT)
    {
        printLog_E("Pin %d is an INPUT, it cannot blink", static_cast<int>(pin_));
        return false;
    }
    if (hmi_direction_ != GpioDirection::OUTPUT)
    {
        printLog_E("Pin %d direction is neither INPUT nor OUTPUT", static_cast<int>(pin_));
        return false;
    }
    time_low_ = time_low;
    time_high_ = time_high;
    interval_ = time_low;
    return true;
}

void LedHandle::play_led_pattern(LedPatternId pattern_id)
{
    uint64_t low = 0;
    uint64_t high = 0;
    for (size_t i = 0; i < sizeof(kLedPatterns) / sizeof(kLedPatterns[0]); ++i)
    {
        if (kLedPatterns[i].id == pattern_id)
        {
            low = kLedPatterns[i].time_low_ms;
            high = kLedPatterns[i].time_high_ms;
        }
    }

    stop();
    config_blink(low, high);
    start();
}

}
