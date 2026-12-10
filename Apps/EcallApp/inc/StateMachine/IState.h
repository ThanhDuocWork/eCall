#ifndef ISTATE_H
#define ISTATE_H
#include <cstdint>

#include "MessageHandler.h"

namespace emergency_call
{
class IState
{
public:
    // Destroy the state
    virtual ~IState()
    {
    }
    // Return the state id
    virtual int32_t id() const = 0;
    // Return the state name for logs
    virtual const char* name() const = 0;
    // Run the entry action
    virtual void on_enter() = 0;
    // Run the exit action
    virtual void on_exit() = 0;
    // Handle an event, returns the next state id or id() to stay
    virtual int32_t on_event(const utils::EventData& event) = 0;
    // Return a state to move to right after on_enter, or id() to stay
    virtual int32_t completion_target() const
    {
        return id();
    }
};
}

#endif
