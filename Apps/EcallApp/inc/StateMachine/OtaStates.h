#ifndef OTA_STATES_H
#define OTA_STATES_H
#include <cstdint>
#include <functional>
#include <string>

#include "IState.h"
#include "McuStatus.h"
#include "StateMachine.h"

namespace emergency_call
{
enum OtaState : int32_t
{
    OTA_IDLE = 100,
    OTA_REQUESTED,
    OTA_RUNNING,
    OTA_TRIAL,
    OTA_DONE,
    OTA_FAILED,
    OTA_SWAPPING,
    OTA_UNKNOWN
};

struct OtaContext
{
    std::string version;
    std::string url;
    std::string target_version;
    std::string reported_version;
};

class OtaIdleState : public IState
{
public:
    // Bind the state to the shared OTA data so it can forget the target version
    explicit OtaIdleState(OtaContext& context);
    // Return the state id
    int32_t id() const override
    {
        return OTA_IDLE;
    }
    // Return the state name
    const char* name() const override
    {
        return "OTA_IDLE";
    }
    // Forget the target version and wait for an OTA request or an OTA started elsewhere
    void on_enter() override;
    // Forget the pending reconcile OTA_GET_STATUS
    void on_exit() override;
    // Send one OTA_GET_STATUS when OtaMgrSrv (re)connects, follow an MCU status or the reply to that OTA_GET_STATUS to an OTA in progress
    int32_t on_event(const utils::EventData& event) override;

private:
    // Send the reconcile OTA_GET_STATUS unless one is still pending
    void request_reconcile_status();
    // Take the reply to the reconcile OTA_GET_STATUS, false when it is not ours or failed
    bool accept_status_response(const utils::EventData& event);
    // Follow an OTA in progress on the MCU, stay otherwise
    int32_t on_status(const McuStatus& status);

    OtaContext& context_;
    int32_t status_seq_;
};

class OtaRequestedState : public IState
{
public:
    // Bind the state to the shared OTA request data
    explicit OtaRequestedState(const OtaContext& context);
    // Return the state id
    int32_t id() const override
    {
        return OTA_REQUESTED;
    }
    // Return the state name
    const char* name() const override
    {
        return "OTA_REQUESTED";
    }
    // Send OTA_TRIGGER with the requested version and url
    void on_enter() override;
    // Forget the pending trigger
    void on_exit() override;
    // Go to OTA_RUNNING when the MCU accepted, to OTA_IDLE otherwise, or follow an MCU status that arrives first
    int32_t on_event(const utils::EventData& event) override;

private:
    // Go to OTA_RUNNING when the MCU accepted the trigger, to OTA_IDLE otherwise
    int32_t on_trigger_response(const utils::EventData& event);
    // Follow an OTA in progress reported before the trigger response, stay otherwise
    int32_t on_status(const McuStatus& status);

    const OtaContext& context_;
    int32_t trigger_seq_;
};

class OtaRunningState : public IState
{
public:
    // Initialise the stall poll bookkeeping
    OtaRunningState();
    // Return the state id
    int32_t id() const override
    {
        return OTA_RUNNING;
    }
    // Return the state name
    const char* name() const override
    {
        return "OTA_RUNNING";
    }
    // Log the start of the download and start the stalled-progress timer
    void on_enter() override;
    // Cancel the stall, stall poll and no-contact timers
    void on_exit() override;
    // Log the progress, poll the MCU when progress stalls, go to OTA_SWAPPING, OTA_TRIAL, OTA_DONE, OTA_FAILED from the MCU status or to OTA_UNKNOWN without contact
    int32_t on_event(const utils::EventData& event) override;

private:
    // Handle the stall, stall poll and no-contact timers
    int32_t on_timer(int32_t timer_id);
    // Take the reply to the stall poll, false when it is not ours or failed
    bool accept_status_response(const utils::EventData& event);
    // Restart the stall timer after an OTA_MCU_STATUS, or the no-contact deadline after a poll reply while stalled
    void on_contact(const utils::EventData& event);
    // Map the MCU status to the next state, payload is logged on failure
    int32_t on_status(const McuStatus& status, const std::string& payload);
    // Start polling OTA_GET_STATUS and the no-contact deadline after the stall timer fired
    void on_stall();
    // Send OTA_GET_STATUS unless the previous one is still pending, and restart the stall poll timer
    void on_stall_poll();
    // Stop the stall polling and restart the stall timer after an OTA_MCU_STATUS
    void on_progress_notification();

    int32_t poll_seq_;
    bool stalled_;
};

class OtaSwappingState : public IState
{
public:
    // Initialise the poll bookkeeping
    OtaSwappingState();
    // Return the state id
    int32_t id() const override
    {
        return OTA_SWAPPING;
    }
    // Return the state name
    const char* name() const override
    {
        return "OTA_SWAPPING";
    }
    // Start the swap deadline and the OTA_GET_STATUS poll timer
    void on_enter() override;
    // Cancel the swap deadline and poll timers
    void on_exit() override;
    // Poll the MCU, go to OTA_TRIAL, OTA_DONE, OTA_FAILED from the MCU status or to OTA_UNKNOWN on deadline expiry
    int32_t on_event(const utils::EventData& event) override;

private:
    // Handle the swap deadline and poll timers
    int32_t on_timer(int32_t timer_id);
    // Send OTA_GET_STATUS unless the previous one is still pending, and restart the poll timer
    void poll();
    // Take the reply to the swap poll, false when it is not ours or failed
    bool accept_status_response(const utils::EventData& event);
    // Map the MCU status to the next state, payload is logged on failure
    int32_t on_status(const McuStatus& status, const std::string& payload);

    int32_t poll_seq_;
};

class OtaTrialState : public IState
{
public:
    // Bind the state to the shared OTA data (target and reported versions)
    explicit OtaTrialState(const OtaContext& context);
    // Return the state id
    int32_t id() const override
    {
        return OTA_TRIAL;
    }
    // Return the state name
    const char* name() const override
    {
        return "OTA_TRIAL";
    }
    // Start the trial deadline, check the trial version and start the link observation
    void on_enter() override;
    // Cancel the observation, confirm retry and trial deadline timers
    void on_exit() override;
    // Observe the link, send OTA_CONFIRM, go to OTA_DONE on CONFIRMED, to OTA_FAILED on ROLLED_BACK or ERROR, to OTA_UNKNOWN on deadline expiry
    int32_t on_event(const utils::EventData& event) override;

private:
    // Clear the pending requests and the confirm loop flags
    void reset();
    // Return true when the trial version can be confirmed, log why not otherwise
    bool check_trial_version(const std::string& target, const std::string& reported);
    // Handle the trial deadline, observation and confirm retry timers
    int32_t on_timer(int32_t timer_id);
    // Start the observation window once per entry: send OTA_GET_STATUS and start the observation timer
    void begin_observation();
    // Handle a TRIAL report: prove the link (and confirm at once if the confirm loop waits for it) or stop confirming on a version mismatch, never restart a timer
    void on_trial_report(const std::string& version);
    // Stop the observation and the confirm loop, keep the trial deadline
    void stop_confirming();
    // Send OTA_GET_STATUS and remember its seq, unless one is still pending
    void check_link();
    // End the observation window and start the confirm loop
    void on_observe_timeout();
    // Return true while the confirm loop runs (not stopped by a refusal or a version mismatch)
    bool is_confirm_loop_active() const;
    // Confirm loop step: send OTA_CONFIRM when the link is proven, otherwise send a link check and retry later
    void advance_confirm();
    // Map an MCU status from an OTA_MCU_STATUS notification to the next state
    int32_t on_status(const McuStatus& status, const std::string& payload);
    // Handle the OTA_GET_STATUS response, returns the next state id
    int32_t handle_status_response(const utils::EventData& event);
    // Handle the OTA_CONFIRM response: done on CONFIRMED, stop on NOT_IN_TRIAL or VERSION_MISMATCH, retry later otherwise
    int32_t handle_confirm_response(const utils::EventData& event);
    // Stop confirming after NOT_IN_TRIAL or VERSION_MISMATCH and ask the MCU for its state
    void on_confirm_refused(const std::string& answer);
    // Log a non final OTA_CONFIRM answer, check the link after a failed request, and retry later
    void schedule_confirm_retry(const utils::EventData& event, const std::string& answer);

    const OtaContext& context_;
    std::string version_;
    int32_t status_seq_;
    int32_t confirm_seq_;
    bool observing_;
    bool link_alive_;
    bool confirming_;
    bool confirm_stopped_;
    bool version_mismatch_;
};

class OtaUnknownState : public IState
{
public:
    // Initialise the poll bookkeeping
    OtaUnknownState();
    // Return the state id
    int32_t id() const override
    {
        return OTA_UNKNOWN;
    }
    // Return the state name
    const char* name() const override
    {
        return "OTA_UNKNOWN";
    }
    // Log that the OTA result is unknown and start the slow OTA_GET_STATUS poll, never re-trigger
    void on_enter() override;
    // Cancel the poll timer
    void on_exit() override;
    // Reconcile the region with any later MCU status or OTA_GET_STATUS response
    int32_t on_event(const utils::EventData& event) override;

private:
    // Send OTA_GET_STATUS unless one is still pending, and restart the poll timer
    void poll();
    // Take the reply to the slow poll, false when it is not ours or failed
    bool accept_status_response(const utils::EventData& event);
    // Map the MCU status to the region state it stands for, payload is logged on failure
    int32_t on_status(const McuStatus& status, const std::string& payload);

    int32_t poll_seq_;
};

class OtaResultState : public IState
{
public:
    // Create a terminal state that logs its outcome and returns to OTA_IDLE
    OtaResultState(int32_t state_id, const char* state_name);
    // Return the state id
    int32_t id() const override
    {
        return id_;
    }
    // Return the state name
    const char* name() const override
    {
        return name_;
    }
    // Log the OTA outcome
    void on_enter() override;
    // Leave the result state
    void on_exit() override;
    // Stay, the region leaves this state right after on_enter
    int32_t on_event(const utils::EventData& event) override;
    // Return OTA_IDLE so the region goes back to idle at once
    int32_t completion_target() const override;

private:
    int32_t id_;
    const char* name_;
};

class OtaRegion
{
public:
    // Build the OTA states, ecall_idle tells whether the eCall region is IDLE
    explicit OtaRegion(const std::function<bool()>& ecall_idle);
    // Enter OTA_IDLE
    void start();
    // Exit the current state
    void shutdown();
    // Give an event to the current OTA state
    void dispatch(const utils::EventData& event);
    // Start an OTA when OTA is idle and the eCall region is IDLE, false when refused
    bool request_ota(const std::string& version, const std::string& url);
    // Return the current state name
    const char* current_name() const;

private:
    // Remember the version reported by an OTA_MCU_STATUS or a successful OTA_GET_STATUS
    void update_reported_version(const utils::EventData& event);

    std::function<bool()> ecall_idle_;
    OtaContext context_;
    OtaIdleState idle_;
    OtaRequestedState requested_;
    OtaRunningState running_;
    OtaSwappingState swapping_;
    OtaTrialState trial_;
    OtaUnknownState unknown_;
    OtaResultState done_;
    OtaResultState failed_;
    StateMachine machine_;
};
}

#endif
