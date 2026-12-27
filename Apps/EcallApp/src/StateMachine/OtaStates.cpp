#include "OtaStates.h"

#include "EventHelper.h"
#include "Logger.h"
#include "OtaAdapter.h"

namespace
{
const char* const kLogTag = "OtaStates";
}

namespace emergency_call
{
namespace
{
constexpr int32_t kNoRegionState = -1;
constexpr const char* kResultField = "result";
constexpr const char* kTriggerAccepted = "ACCEPTED";
constexpr const char* kDefaultUrlText = "<default>";

struct McuStateTarget
{
    McuState mcu_state;
    OtaState region_state;
};

const McuStateTarget kMcuStateTargets[] = {
    {McuState::IDLE, OTA_IDLE},          {McuState::DOWNLOADING, OTA_RUNNING},
    {McuState::VERIFYING, OTA_RUNNING},  {McuState::SWAP_REQUESTED, OTA_SWAPPING},
    {McuState::TRIAL, OTA_TRIAL},        {McuState::CONFIRMED, OTA_DONE},
    {McuState::ROLLED_BACK, OTA_FAILED}, {McuState::ERROR, OTA_FAILED},
};

const Transition kOtaTransitions[] = {
    {OTA_IDLE, OTA_REQUESTED},  {OTA_IDLE, OTA_RUNNING},      {OTA_IDLE, OTA_SWAPPING},
    {OTA_IDLE, OTA_TRIAL},      {OTA_REQUESTED, OTA_RUNNING}, {OTA_REQUESTED, OTA_SWAPPING},
    {OTA_REQUESTED, OTA_TRIAL}, {OTA_REQUESTED, OTA_IDLE},    {OTA_RUNNING, OTA_SWAPPING},
    {OTA_RUNNING, OTA_TRIAL},   {OTA_RUNNING, OTA_DONE},      {OTA_RUNNING, OTA_FAILED},
    {OTA_RUNNING, OTA_UNKNOWN}, {OTA_SWAPPING, OTA_TRIAL},    {OTA_SWAPPING, OTA_DONE},
    {OTA_SWAPPING, OTA_FAILED}, {OTA_SWAPPING, OTA_UNKNOWN},  {OTA_TRIAL, OTA_DONE},
    {OTA_TRIAL, OTA_FAILED},    {OTA_TRIAL, OTA_UNKNOWN},     {OTA_UNKNOWN, OTA_DONE},
    {OTA_UNKNOWN, OTA_FAILED},  {OTA_UNKNOWN, OTA_TRIAL},     {OTA_UNKNOWN, OTA_SWAPPING},
    {OTA_UNKNOWN, OTA_RUNNING}, {OTA_UNKNOWN, OTA_IDLE},      {OTA_DONE, OTA_IDLE},
    {OTA_FAILED, OTA_IDLE},
};

int32_t region_state_for(McuState state)
{
    for (size_t i = 0; i < sizeof(kMcuStateTargets) / sizeof(kMcuStateTargets[0]); ++i)
    {
        if (kMcuStateTargets[i].mcu_state == state)
        {
            return kMcuStateTargets[i].region_state;
        }
    }
    return kNoRegionState;
}

bool is_ota_in_progress(int32_t region_state)
{
    return region_state == OTA_RUNNING || region_state == OTA_SWAPPING || region_state == OTA_TRIAL;
}
}

OtaIdleState::OtaIdleState(OtaContext& context) : context_(context), status_seq_(0)
{
}

void OtaIdleState::on_enter()
{
    context_.target_version.clear();
    status_seq_ = 0;
    printLog_I("OTA_IDLE");
}

void OtaIdleState::on_exit()
{
    status_seq_ = 0;
}

int32_t OtaIdleState::on_event(const utils::EventData& event)
{
    const int32_t message_id = event.get_message_id();
    if (message_id == message::OTA_SERVICE_CONNECTED)
    {
        request_reconcile_status();
        return id();
    }
    if (message_id == svc::cmd::kOtaGetStatus && !accept_status_response(event))
    {
        return id();
    }
    McuStatus status;
    if (!read_any_status(event, status))
    {
        return id();
    }
    return on_status(status);
}

void OtaIdleState::request_reconcile_status()
{
    if (status_seq_ != 0)
    {
        return;
    }
    printLog_I("Connected to OtaMgrSrv, asking the MCU for its OTA state");
    status_seq_ = OtaAdapter::get_instance().get_status();
}

bool OtaIdleState::accept_status_response(const utils::EventData& event)
{
    if (!take_own_status_response(event, status_seq_, "OTA_IDLE reconcile request"))
    {
        return false;
    }
    if (event.result != svc::result::kOk)
    {
        printLog_W("Reconcile OTA_GET_STATUS failed: %s, waiting for OTA_MCU_STATUS",
                   svc::result_to_string(event.result));
        return false;
    }
    return true;
}

int32_t OtaIdleState::on_status(const McuStatus& status)
{
    const int32_t target = region_state_for(status.state);
    if (!is_ota_in_progress(target))
    {
        printLog_I("MCU status %s version %s, OTA_IDLE kept", status.name.c_str(), or_unknown(status.version));
        return id();
    }
    printLog_I("OTA in progress on the MCU: %s %d%% version %s", status.name.c_str(), status.progress,
               or_unknown(status.version));
    return target;
}

OtaRequestedState::OtaRequestedState(const OtaContext& context) : context_(context), trigger_seq_(0)
{
}

void OtaRequestedState::on_enter()
{
    printLog_I("OTA_REQUESTED version=%s url=%s", context_.version.c_str(),
               context_.url.empty() ? kDefaultUrlText : context_.url.c_str());
    trigger_seq_ = OtaAdapter::get_instance().trigger(context_.version, context_.url);
}

void OtaRequestedState::on_exit()
{
    trigger_seq_ = 0;
}

int32_t OtaRequestedState::on_event(const utils::EventData& event)
{
    if (is_response(event, svc::cmd::kOtaTrigger, trigger_seq_))
    {
        return on_trigger_response(event);
    }
    McuStatus status;
    if (!read_any_status(event, status))
    {
        return id();
    }
    return on_status(status);
}

int32_t OtaRequestedState::on_trigger_response(const utils::EventData& event)
{
    std::string answer;
    if (event.result == svc::result::kOk && event_field(event, kResultField, answer) && answer == kTriggerAccepted)
    {
        printLog_I("OTA accepted by the MCU");
        return OTA_RUNNING;
    }
    printLog_W("OTA not started: %s %s", svc::result_to_string(event.result), event.payload.c_str());
    return OTA_IDLE;
}

int32_t OtaRequestedState::on_status(const McuStatus& status)
{
    const int32_t target = region_state_for(status.state);
    if (!is_ota_in_progress(target))
    {
        return id();
    }
    printLog_I("MCU status %s before the trigger response", status.name.c_str());
    return target;
}

OtaRunningState::OtaRunningState() : poll_seq_(0), stalled_(false)
{
}

void OtaRunningState::on_enter()
{
    poll_seq_ = 0;
    stalled_ = false;
    printLog_I("OTA_RUNNING: OTA_GET_STATUS polling starts after %u ms without OTA_MCU_STATUS",
               static_cast<unsigned>(ecall::kOtaProgressStallMs));
    start_timer(message::TIMER_OTA_PROGRESS_STALL, ecall::kOtaProgressStallMs);
}

void OtaRunningState::on_exit()
{
    cancel_timer(message::TIMER_OTA_PROGRESS_STALL);
    cancel_timer(message::TIMER_OTA_STALL_POLL);
    cancel_timer(message::TIMER_OTA_NO_CONTACT);
    poll_seq_ = 0;
    stalled_ = false;
}

int32_t OtaRunningState::on_event(const utils::EventData& event)
{
    if (is_any_timer(event))
    {
        return on_timer(event.seq);
    }
    if (event.get_message_id() == svc::cmd::kOtaGetStatus && !accept_status_response(event))
    {
        return id();
    }
    McuStatus status;
    if (!read_any_status(event, status))
    {
        return id();
    }
    on_contact(event);
    return on_status(status, event.payload);
}

int32_t OtaRunningState::on_timer(int32_t timer_id)
{
    switch (timer_id)
    {
    case message::TIMER_OTA_PROGRESS_STALL:
        on_stall();
        return id();
    case message::TIMER_OTA_STALL_POLL:
        on_stall_poll();
        return id();
    case message::TIMER_OTA_NO_CONTACT:
        printLog_E("No contact with the MCU for %u ms while the OTA was running",
                   static_cast<unsigned>(ecall::kOtaNoContactMs));
        return OTA_UNKNOWN;
    default:
        return id();
    }
}

bool OtaRunningState::accept_status_response(const utils::EventData& event)
{
    if (!take_own_status_response(event, poll_seq_, "OTA_RUNNING poll"))
    {
        return false;
    }
    if (event.result != svc::result::kOk)
    {
        printLog_I("OTA_GET_STATUS in OTA_RUNNING: %s", svc::result_to_string(event.result));
        return false;
    }
    return true;
}

void OtaRunningState::on_contact(const utils::EventData& event)
{
    if (event.get_message_id() == svc::cmd::kOtaMcuStatus)
    {
        on_progress_notification();
    }
    else if (stalled_)
    {
        start_timer(message::TIMER_OTA_NO_CONTACT, ecall::kOtaNoContactMs);
    }
}

int32_t OtaRunningState::on_status(const McuStatus& status, const std::string& payload)
{
    if (is_progress_state(status.state))
    {
        printLog_I("OTA %s %d%%", status.name.c_str(), status.progress);
        return id();
    }
    if (status.state == McuState::IDLE)
    {
        printLog_E("MCU back to IDLE without outcome: %s", payload.c_str());
        return OTA_FAILED;
    }
    const int32_t target = region_state_for(status.state);
    if (target == OTA_FAILED)
    {
        printLog_E("OTA failed: %s", payload.c_str());
        return OTA_FAILED;
    }
    if (target == kNoRegionState)
    {
        printLog_W("MCU status %s ignored in OTA_RUNNING", status.name.c_str());
        return id();
    }
    printLog_I("MCU reported %s %s", status.name.c_str(), or_unknown(status.version));
    return target;
}

void OtaRunningState::on_stall()
{
    stalled_ = true;
    printLog_W("No OTA_MCU_STATUS for %u ms, OTA_GET_STATUS every %u ms, result unknown after %u ms without contact",
               static_cast<unsigned>(ecall::kOtaProgressStallMs), static_cast<unsigned>(ecall::kOtaStallPollMs),
               static_cast<unsigned>(ecall::kOtaNoContactMs));
    start_timer(message::TIMER_OTA_NO_CONTACT, ecall::kOtaNoContactMs);
    on_stall_poll();
}

void OtaRunningState::on_stall_poll()
{
    if (!stalled_)
    {
        return;
    }
    if (poll_seq_ == 0)
    {
        poll_seq_ = OtaAdapter::get_instance().get_status();
    }
    else
    {
        printLog_D("OTA_GET_STATUS still pending while progress is stalled, poll skipped");
    }
    start_timer(message::TIMER_OTA_STALL_POLL, ecall::kOtaStallPollMs);
}

void OtaRunningState::on_progress_notification()
{
    if (stalled_)
    {
        printLog_I("OTA_MCU_STATUS received, stall polling stopped");
    }
    stalled_ = false;
    cancel_timer(message::TIMER_OTA_STALL_POLL);
    cancel_timer(message::TIMER_OTA_NO_CONTACT);
    start_timer(message::TIMER_OTA_PROGRESS_STALL, ecall::kOtaProgressStallMs);
}

OtaSwappingState::OtaSwappingState() : poll_seq_(0)
{
}

void OtaSwappingState::on_enter()
{
    poll_seq_ = 0;
    printLog_I("OTA_SWAPPING: MCU reboots to swap, deadline %u ms, OTA_GET_STATUS every %u ms",
               static_cast<unsigned>(ecall::kOtaSwapDeadlineMs), static_cast<unsigned>(ecall::kOtaSwapPollMs));
    start_timer(message::TIMER_OTA_SWAP_DEADLINE, ecall::kOtaSwapDeadlineMs);
    start_timer(message::TIMER_OTA_SWAP_POLL, ecall::kOtaSwapPollMs);
}

void OtaSwappingState::on_exit()
{
    cancel_timer(message::TIMER_OTA_SWAP_DEADLINE);
    cancel_timer(message::TIMER_OTA_SWAP_POLL);
    poll_seq_ = 0;
}

int32_t OtaSwappingState::on_event(const utils::EventData& event)
{
    if (is_any_timer(event))
    {
        return on_timer(event.seq);
    }
    if (event.get_message_id() == svc::cmd::kOtaGetStatus && !accept_status_response(event))
    {
        return id();
    }
    McuStatus status;
    if (!read_any_status(event, status))
    {
        return id();
    }
    return on_status(status, event.payload);
}

int32_t OtaSwappingState::on_timer(int32_t timer_id)
{
    switch (timer_id)
    {
    case message::TIMER_OTA_SWAP_DEADLINE:
        printLog_E("OTA swap not finished after %u ms (no TRIAL from the MCU)",
                   static_cast<unsigned>(ecall::kOtaSwapDeadlineMs));
        return OTA_UNKNOWN;
    case message::TIMER_OTA_SWAP_POLL:
        poll();
        return id();
    default:
        return id();
    }
}

void OtaSwappingState::poll()
{
    if (poll_seq_ == 0)
    {
        poll_seq_ = OtaAdapter::get_instance().get_status();
    }
    else
    {
        printLog_D("OTA_GET_STATUS still pending during the swap, poll skipped");
    }
    start_timer(message::TIMER_OTA_SWAP_POLL, ecall::kOtaSwapPollMs);
}

bool OtaSwappingState::accept_status_response(const utils::EventData& event)
{
    if (!take_own_status_response(event, poll_seq_, "OTA_SWAPPING poll"))
    {
        return false;
    }
    if (event.result != svc::result::kOk)
    {
        printLog_I("OTA_GET_STATUS during the swap: %s (expected while the MCU reboots)",
                   svc::result_to_string(event.result));
        return false;
    }
    return true;
}

int32_t OtaSwappingState::on_status(const McuStatus& status, const std::string& payload)
{
    if (status.state == McuState::TRIAL)
    {
        printLog_I("MCU reported TRIAL %s, swap finished", or_unknown(status.version));
        return OTA_TRIAL;
    }
    if (status.state == McuState::CONFIRMED)
    {
        printLog_I("MCU reported CONFIRMED %s during the swap", or_unknown(status.version));
        return OTA_DONE;
    }
    if (is_failure_state(status.state))
    {
        printLog_E("OTA swap failed: %s", payload.c_str());
        return OTA_FAILED;
    }
    if (status.state == McuState::SWAP_REQUESTED)
    {
        printLog_D("MCU still SWAP_REQUESTED");
        return id();
    }
    printLog_W("MCU status %s ignored in OTA_SWAPPING", status.name.c_str());
    return id();
}

OtaUnknownState::OtaUnknownState() : poll_seq_(0)
{
}

void OtaUnknownState::on_enter()
{
    poll_seq_ = 0;
    printLog_W("OTA result unknown: MCU not reachable or no final state; not assuming rollback, not re-triggering "
               "(OTA_GET_STATUS every %u ms until the MCU reports its state)",
               static_cast<unsigned>(ecall::kOtaUnknownPollMs));
    start_timer(message::TIMER_OTA_UNKNOWN_POLL, ecall::kOtaUnknownPollMs);
}

void OtaUnknownState::on_exit()
{
    cancel_timer(message::TIMER_OTA_UNKNOWN_POLL);
    poll_seq_ = 0;
}

int32_t OtaUnknownState::on_event(const utils::EventData& event)
{
    if (is_timer(event, message::TIMER_OTA_UNKNOWN_POLL))
    {
        poll();
        return id();
    }
    if (event.get_message_id() == svc::cmd::kOtaGetStatus && !accept_status_response(event))
    {
        return id();
    }
    McuStatus status;
    if (!read_any_status(event, status))
    {
        return id();
    }
    return on_status(status, event.payload);
}

void OtaUnknownState::poll()
{
    if (poll_seq_ == 0)
    {
        poll_seq_ = OtaAdapter::get_instance().get_status();
    }
    start_timer(message::TIMER_OTA_UNKNOWN_POLL, ecall::kOtaUnknownPollMs);
}

bool OtaUnknownState::accept_status_response(const utils::EventData& event)
{
    if (!take_own_status_response(event, poll_seq_, "OTA_UNKNOWN poll"))
    {
        return false;
    }
    if (event.result != svc::result::kOk)
    {
        printLog_D("OTA_GET_STATUS in OTA_UNKNOWN: %s", svc::result_to_string(event.result));
        return false;
    }
    return true;
}

int32_t OtaUnknownState::on_status(const McuStatus& status, const std::string& payload)
{
    printLog_I("Reconciling OTA_UNKNOWN with MCU state %s version %s", status.name.c_str(), or_unknown(status.version));
    const int32_t target = region_state_for(status.state);
    if (target == kNoRegionState)
    {
        printLog_W("MCU status %s ignored in OTA_UNKNOWN", status.name.c_str());
        return id();
    }
    if (target == OTA_FAILED)
    {
        printLog_E("OTA failed: %s", payload.c_str());
    }
    return target;
}

OtaResultState::OtaResultState(int32_t state_id, const char* state_name) : id_(state_id), name_(state_name)
{
}

void OtaResultState::on_enter()
{
    printLog_I("%s", name_);
}

void OtaResultState::on_exit()
{
}

int32_t OtaResultState::on_event(const utils::EventData& event)
{
    (void)event;
    return id();
}

int32_t OtaResultState::completion_target() const
{
    return OTA_IDLE;
}

OtaRegion::OtaRegion(const std::function<bool()>& ecall_idle)
    : ecall_idle_(ecall_idle), idle_(context_), requested_(context_), trial_(context_), done_(OTA_DONE, "OTA_DONE"),
      failed_(OTA_FAILED, "OTA_FAILED"), machine_("OTA")
{
    machine_.add_state(&idle_);
    machine_.add_state(&requested_);
    machine_.add_state(&running_);
    machine_.add_state(&swapping_);
    machine_.add_state(&trial_);
    machine_.add_state(&unknown_);
    machine_.add_state(&done_);
    machine_.add_state(&failed_);
    machine_.add_transitions(kOtaTransitions, sizeof(kOtaTransitions) / sizeof(kOtaTransitions[0]));
    machine_.set_initial(OTA_IDLE);
}

void OtaRegion::start()
{
    machine_.start();
}

void OtaRegion::shutdown()
{
    machine_.shutdown();
}

void OtaRegion::dispatch(const utils::EventData& event)
{
    update_reported_version(event);
    machine_.dispatch(event);
}

void OtaRegion::update_reported_version(const utils::EventData& event)
{
    const int32_t message_id = event.get_message_id();
    const bool is_status = message_id == svc::cmd::kOtaMcuStatus ||
                           (message_id == svc::cmd::kOtaGetStatus && event.result == svc::result::kOk);
    McuStatus status;
    if (is_status && parse_mcu_status(event.payload, status))
    {
        context_.reported_version = status.version;
    }
}

bool OtaRegion::request_ota(const std::string& version, const std::string& url)
{
    if (machine_.current() != OTA_IDLE)
    {
        printLog_W("OTA request refused: OTA region is %s", machine_.current_name());
        return false;
    }
    if (!ecall_idle_ || !ecall_idle_())
    {
        printLog_W("OTA request refused: eCall region is not IDLE");
        return false;
    }
    context_.version = version;
    context_.url = url;
    context_.target_version = version;
    return machine_.transition_to(OTA_REQUESTED);
}

const char* OtaRegion::current_name() const
{
    return machine_.current_name();
}
}
