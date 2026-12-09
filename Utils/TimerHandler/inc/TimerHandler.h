#ifndef TIME_HANDLER
#define TIME_HANDLER

#include <atomic>
#include <chrono>
#include <functional>
#include <iostream>
#include <thread>

namespace utils
{

class TimerHandler
{
public:
    TimerHandler() = delete;
    // Create a stopped timer that calls callback every duration milliseconds once started
    TimerHandler(std::function<void()> callback, uint duration)
        : active_(false), duration_(duration), callback_(callback)
    {
    }
    // Destroy the timer
    ~TimerHandler() = default;
    // Start the timer thread when it is not active
    void start();
    // Deactivate the timer and join its thread
    void stop();
    // Return true while the timer thread is meant to run
    bool is_active() const;
    // Set the active flag without joining, so the timer thread can end its own loop
    void set_active(bool active);
    // Return the period in milliseconds
    uint duration() const;
    // Set the period in milliseconds, used from the next period on
    void set_duration(uint duration);

private:
    // Call the callback every period while the timer is active
    void run_loop();
    // Sleep one period in small ticks, returns false as soon as the timer is deactivated
    bool wait_one_period();

    std::atomic<bool> active_;
    std::atomic<uint> duration_;
    std::function<void()> callback_;
    std::thread thread_;
};

}

#endif
