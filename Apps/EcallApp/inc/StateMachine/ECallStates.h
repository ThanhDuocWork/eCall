#ifndef ECALL_STATES_H
#define ECALL_STATES_H
#include <cstdint>

#include "IState.h"
#include "StateMachine.h"

namespace emergency_call
{
enum ECallState : int32_t
{
    ECALL_IDLE = 0,
    ECALL_PRE_CALL,
    ECALL_SENDING_MSD,
    ECALL_CALL_ACTIVE,
    ECALL_CALLBACK_WAIT
};

class ECallIdleState : public IState
{
public:
    // Return the state id
    int32_t id() const override
    {
        return ECALL_IDLE;
    }
    // Return the state name
    const char* name() const override
    {
        return "IDLE";
    }
    // Wait for the SOS key
    void on_enter() override;
    // Leave the idle state
    void on_exit() override;
    // Go to PRE_CALL on key 's'
    int32_t on_event(const utils::EventData& event) override;
};

class ECallPreCallState : public IState
{
public:
    // Create the state with no pending audio request
    ECallPreCallState();
    // Return the state id
    int32_t id() const override
    {
        return ECALL_PRE_CALL;
    }
    // Return the state name
    const char* name() const override
    {
        return "PRE_CALL";
    }
    // Play the warning audio and start the cancel window timer
    void on_enter() override;
    // Cancel the cancel window timer
    void on_exit() override;
    // Go to IDLE on key 'c', to SENDING_MSD when the timer expires
    int32_t on_event(const utils::EventData& event) override;

private:
    int32_t audio_seq_;
};

class ECallSendingMsdState : public IState
{
public:
    // Create the state with no pending publish
    ECallSendingMsdState();
    // Return the state id
    int32_t id() const override
    {
        return ECALL_SENDING_MSD;
    }
    // Return the state name
    const char* name() const override
    {
        return "SENDING_MSD";
    }
    // Publish the MSD over MQTT
    void on_enter() override;
    // Forget the pending publish
    void on_exit() override;
    // Go to CALL_ACTIVE on a successful publish response, to IDLE on any failure
    int32_t on_event(const utils::EventData& event) override;

private:
    int32_t publish_seq_;
};

class ECallActiveState : public IState
{
public:
    // Return the state id
    int32_t id() const override
    {
        return ECALL_CALL_ACTIVE;
    }
    // Return the state name
    const char* name() const override
    {
        return "CALL_ACTIVE";
    }
    // Log the simulated voice call
    void on_enter() override;
    // Leave the call
    void on_exit() override;
    // Go to CALLBACK_WAIT on key 'h'
    int32_t on_event(const utils::EventData& event) override;
};

class ECallCallbackWaitState : public IState
{
public:
    // Return the state id
    int32_t id() const override
    {
        return ECALL_CALLBACK_WAIT;
    }
    // Return the state name
    const char* name() const override
    {
        return "CALLBACK_WAIT";
    }
    // Start the callback window timer
    void on_enter() override;
    // Cancel the callback window timer
    void on_exit() override;
    // Go to IDLE when the timer expires, to CALL_ACTIVE on an MQTT callback message
    int32_t on_event(const utils::EventData& event) override;
};

class ECallRegion
{
public:
    // Build the eCall states and their transition table
    ECallRegion();
    // Enter IDLE
    void start();
    // Exit the current state
    void shutdown();
    // Give an event to the current eCall state
    void dispatch(const utils::EventData& event);
    // Return true while the eCall region is IDLE
    bool is_idle() const;
    // Return the current state name
    const char* current_name() const;

private:
    ECallIdleState idle_;
    ECallPreCallState pre_call_;
    ECallSendingMsdState sending_msd_;
    ECallActiveState call_active_;
    ECallCallbackWaitState callback_wait_;
    StateMachine machine_;
};
}

#endif
