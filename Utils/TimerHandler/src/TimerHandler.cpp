#include "TimerHandler.h"

#include "Logger.h"

namespace
{
const char* const kLogTag = "TimerHandler";
}

namespace utils
{

static const uint kTickMs = 10;

void TimerHandler::start()
{
    if (active_)
    {
        return;
    }
    active_ = true;
    printLog_D("Timer start, period %u ms", duration_.load());
    thread_ = std::thread([this]() { run_loop(); });
}

void TimerHandler::run_loop()
{
    while (active_)
    {
        if (wait_one_period() && active_)
        {
            callback_();
        }
    }
}

bool TimerHandler::wait_one_period()
{
    for (uint i = 0; i < (duration_ / kTickMs); i++)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(kTickMs));
        if (!active_)
        {
            return false;
        }
    }
    return true;
}

void TimerHandler::stop()
{
    active_ = false;
    if (thread_.joinable())
    {
        thread_.join();
    }
    printLog_D("Timer stop");
}

bool TimerHandler::is_active() const
{
    return active_;
}

void TimerHandler::set_active(bool active)
{
    active_ = active;
}

uint TimerHandler::duration() const
{
    return duration_;
}

void TimerHandler::set_duration(uint duration)
{
    duration_ = duration;
}

}
