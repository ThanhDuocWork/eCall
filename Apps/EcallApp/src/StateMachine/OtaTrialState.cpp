#include "OtaStates.h"

#include "EventHelper.h"
#include "Logger.h"
#include "OtaAdapter.h"

namespace
{
const char* const kLogTag = "OtaTrialState";
}

namespace emergency_call
{
namespace
{
constexpr const char* kResultField = "result";
constexpr const char* kConfirmConfirmed = "CONFIRMED";
constexpr const char* kConfirmNotInTrial = "NOT_IN_TRIAL";
constexpr const char* kConfirmVersionMismatch = "VERSION_MISMATCH";
constexpr const char* kConfirmSelftestNotReady = "SELFTEST_NOT_READY";

std::string confirm_answer(const utils::EventData& event)
{
    std::string answer;
    if (event.result != svc::result::kOk || !event_field(event, kResultField, answer))
    {
        return std::string();
    }
    return answer;
}
}

OtaTrialState::OtaTrialState(const OtaContext& context)
    : context_(context), status_seq_(0), confirm_seq_(0), observing_(false), link_alive_(false), confirming_(false),
      confirm_stopped_(false), version_mismatch_(false)
{
}

void OtaTrialState::on_enter()
{
    reset();
    const std::string& target = context_.target_version;
    const std::string& reported = context_.reported_version;
    version_ = target.empty() ? reported : target;
    start_timer(message::TIMER_OTA_TRIAL_DEADLINE, ecall::kOtaTrialDeadlineMs);
    printLog_I("OTA_TRIAL: MCU runs %s, it rolls back by itself after %u ms without OTA_CONFIRM (Pi deadline %u ms)",
               or_unknown(reported), static_cast<unsigned>(ecall::kOtaMcuTrialTimeoutMs),
               static_cast<unsigned>(ecall::kOtaTrialDeadlineMs));
    if (check_trial_version(target, reported))
    {
        begin_observation();
    }
}

void OtaTrialState::on_exit()
{
    cancel_timer(message::TIMER_OTA_TRIAL_OBSERVE);
    cancel_timer(message::TIMER_OTA_CONFIRM_RETRY);
    cancel_timer(message::TIMER_OTA_TRIAL_DEADLINE);
    reset();
}

void OtaTrialState::reset()
{
    status_seq_ = 0;
    confirm_seq_ = 0;
    observing_ = false;
    link_alive_ = false;
    confirming_ = false;
    confirm_stopped_ = false;
    version_mismatch_ = false;
}

bool OtaTrialState::check_trial_version(const std::string& target, const std::string& reported)
{
    if (target.empty())
    {
        printLog_W("OTA target version unknown (OTA started outside the app), using the reported version %s",
                   or_unknown(reported));
    }
    else if (reported != target)
    {
        printLog_E("MCU trial version %s != target %s, OTA_CONFIRM not sent, waiting for the MCU rollback",
                   or_unknown(reported), target.c_str());
        version_mismatch_ = true;
        return false;
    }
    if (version_.empty())
    {
        printLog_E("Trial version unknown, OTA_CONFIRM not sent, waiting for the MCU rollback");
        return false;
    }
    return true;
}

int32_t OtaTrialState::on_event(const utils::EventData& event)
{
    if (is_any_timer(event))
    {
        return on_timer(event.seq);
    }
    if (status_seq_ != 0 && is_response(event, svc::cmd::kOtaGetStatus, status_seq_))
    {
        status_seq_ = 0;
        return handle_status_response(event);
    }
    if (confirm_seq_ != 0 && is_response(event, svc::cmd::kOtaConfirm, confirm_seq_))
    {
        confirm_seq_ = 0;
        return handle_confirm_response(event);
    }
    McuStatus status;
    if (!read_mcu_status(event, status))
    {
        return id();
    }
    return on_status(status, event.payload);
}

int32_t OtaTrialState::on_timer(int32_t timer_id)
{
    switch (timer_id)
    {
    case message::TIMER_OTA_TRIAL_DEADLINE:
        printLog_E("OTA trial of %s not finished after %u ms (no CONFIRMED or ROLLED_BACK)", or_unknown(version_),
                   static_cast<unsigned>(ecall::kOtaTrialDeadlineMs));
        return OTA_UNKNOWN;
    case message::TIMER_OTA_TRIAL_OBSERVE:
        on_observe_timeout();
        return id();
    case message::TIMER_OTA_CONFIRM_RETRY:
        advance_confirm();
        return id();
    default:
        return id();
    }
}

void OtaTrialState::begin_observation()
{
    observing_ = true;
    printLog_I("Observing trial version %s for %u ms before OTA_CONFIRM", version_.c_str(),
               static_cast<unsigned>(ecall::kOtaTrialObserveMs));
    check_link();
    start_timer(message::TIMER_OTA_TRIAL_OBSERVE, ecall::kOtaTrialObserveMs);
}

void OtaTrialState::stop_confirming()
{
    observing_ = false;
    confirming_ = false;
    cancel_timer(message::TIMER_OTA_TRIAL_OBSERVE);
    cancel_timer(message::TIMER_OTA_CONFIRM_RETRY);
}

void OtaTrialState::on_trial_report(const std::string& version)
{
    if (version_.empty() || version_mismatch_)
    {
        return;
    }
    if (version.empty())
    {
        printLog_W("TRIAL reported without a version, ignored");
        return;
    }
    if (version != version_)
    {
        version_mismatch_ = true;
        printLog_E("MCU trial version %s != %s, OTA_CONFIRM stopped, waiting for the MCU rollback", or_unknown(version),
                   version_.c_str());
        stop_confirming();
        return;
    }
    if (link_alive_)
    {
        printLog_D("TRIAL %s reported again, observation window and deadlines not restarted", version_.c_str());
        return;
    }
    link_alive_ = true;
    printLog_I("Link to the MCU proven in TRIAL %s", version_.c_str());
    if (is_confirm_loop_active() && confirm_seq_ == 0)
    {
        cancel_timer(message::TIMER_OTA_CONFIRM_RETRY);
        advance_confirm();
    }
}

void OtaTrialState::check_link()
{
    if (status_seq_ != 0)
    {
        printLog_D("OTA_GET_STATUS still pending in OTA_TRIAL, not sent again");
        return;
    }
    status_seq_ = OtaAdapter::get_instance().get_status();
}

void OtaTrialState::on_observe_timeout()
{
    if (!observing_)
    {
        return;
    }
    observing_ = false;
    confirming_ = true;
    advance_confirm();
}

bool OtaTrialState::is_confirm_loop_active() const
{
    return confirming_ && !confirm_stopped_ && !version_mismatch_;
}

void OtaTrialState::advance_confirm()
{
    if (!is_confirm_loop_active())
    {
        return;
    }
    if (!link_alive_)
    {
        printLog_W("No TRIAL %s report from the MCU yet, link check now and every %u ms until the trial deadline",
                   version_.c_str(), static_cast<unsigned>(ecall::kOtaConfirmRetryMs));
        check_link();
        start_timer(message::TIMER_OTA_CONFIRM_RETRY, ecall::kOtaConfirmRetryMs);
        return;
    }
    if (confirm_seq_ != 0)
    {
        printLog_D("OTA_CONFIRM %s still pending, retry postponed", version_.c_str());
        start_timer(message::TIMER_OTA_CONFIRM_RETRY, ecall::kOtaConfirmRetryMs);
        return;
    }
    printLog_I("Link to the MCU alive in TRIAL %s, sending OTA_CONFIRM", version_.c_str());
    confirm_seq_ = OtaAdapter::get_instance().confirm(version_);
}

int32_t OtaTrialState::on_status(const McuStatus& status, const std::string& payload)
{
    if (status.state == McuState::CONFIRMED)
    {
        printLog_I("MCU reported CONFIRMED %s", or_unknown(status.version));
        return OTA_DONE;
    }
    if (is_failure_state(status.state))
    {
        printLog_E("OTA trial failed: %s", payload.c_str());
        return OTA_FAILED;
    }
    if (status.state == McuState::TRIAL)
    {
        on_trial_report(status.version);
        return id();
    }
    printLog_I("MCU status %s in OTA_TRIAL", status.name.c_str());
    return id();
}

int32_t OtaTrialState::handle_status_response(const utils::EventData& event)
{
    McuStatus status;
    if (event.result != svc::result::kOk || !parse_mcu_status(event.payload, status))
    {
        printLog_W("OTA_GET_STATUS in OTA_TRIAL failed: %s %s", svc::result_to_string(event.result),
                   event.payload.c_str());
        return id();
    }
    printLog_I("OTA_GET_STATUS in OTA_TRIAL: state=%s version=%s", status.name.c_str(), or_unknown(status.version));
    if (status.state == McuState::TRIAL)
    {
        on_trial_report(status.version);
        return id();
    }
    if (status.state == McuState::CONFIRMED)
    {
        return OTA_DONE;
    }
    if (is_failure_state(status.state))
    {
        printLog_E("OTA trial failed: %s", event.payload.c_str());
        return OTA_FAILED;
    }
    return id();
}

int32_t OtaTrialState::handle_confirm_response(const utils::EventData& event)
{
    const std::string answer = confirm_answer(event);
    if (answer == kConfirmConfirmed)
    {
        printLog_I("MCU confirmed version %s", version_.c_str());
        return OTA_DONE;
    }
    if (!is_confirm_loop_active())
    {
        printLog_I("OTA_CONFIRM %s answer %s %s ignored, confirming stopped", version_.c_str(),
                   svc::result_to_string(event.result), event.payload.c_str());
        return id();
    }
    if (answer == kConfirmNotInTrial || answer == kConfirmVersionMismatch)
    {
        on_confirm_refused(answer);
        return id();
    }
    schedule_confirm_retry(event, answer);
    return id();
}

void OtaTrialState::on_confirm_refused(const std::string& answer)
{
    confirm_stopped_ = true;
    cancel_timer(message::TIMER_OTA_CONFIRM_RETRY);
    printLog_E("OTA_CONFIRM %s refused by the MCU: %s, confirming stopped, asking the MCU for its state",
               version_.c_str(), answer.c_str());
    check_link();
}

void OtaTrialState::schedule_confirm_retry(const utils::EventData& event, const std::string& answer)
{
    if (answer == kConfirmSelftestNotReady)
    {
        printLog_I("MCU self-test of %s not ready yet, OTA_CONFIRM again in %u ms", version_.c_str(),
                   static_cast<unsigned>(ecall::kOtaConfirmRetryMs));
    }
    else
    {
        printLog_W("OTA_CONFIRM %s not accepted: %s %s, OTA_CONFIRM again in %u ms", version_.c_str(),
                   svc::result_to_string(event.result), event.payload.c_str(),
                   static_cast<unsigned>(ecall::kOtaConfirmRetryMs));
        if (event.result != svc::result::kOk)
        {
            check_link();
        }
    }
    start_timer(message::TIMER_OTA_CONFIRM_RETRY, ecall::kOtaConfirmRetryMs);
}
}
