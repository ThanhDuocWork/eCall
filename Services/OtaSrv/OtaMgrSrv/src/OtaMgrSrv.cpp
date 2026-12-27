#include "OtaMgrSrv.h"

#include <chrono>
#include <system_error>

namespace
{
const char* const kLogTag = "OtaMgrSrv";
}

namespace
{
constexpr size_t kMaxQueuedRequests = 8;
constexpr int kUartReopenIntervalMs = 5000;
constexpr int kUartReadTimeoutMs = 200;
constexpr size_t kUartReadBufferSize = 256;
constexpr size_t kNackCmdIndex = 0;
constexpr size_t kNackReasonIndex = 1;
constexpr uint8_t kNackReasonMissing = 0;

typedef bool (*BodyBuilder)(const std::string& text, std::vector<uint8_t>& body);

struct RequestBody
{
    int32_t id;
    BodyBuilder build;
};

std::string bytes_to_hex(const std::vector<uint8_t>& data)
{
    static const char kHexDigits[] = "0123456789ABCDEF";
    std::string out;
    for (size_t i = 0; i < data.size(); ++i)
    {
        if (i != 0)
        {
            out.push_back(' ');
        }
        out.push_back(kHexDigits[(data[i] >> ota::kNibbleBits) & ota::kNibbleMask]);
        out.push_back(kHexDigits[data[i] & ota::kNibbleMask]);
    }
    return out;
}

uint64_t monotonic_ms()
{
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

int32_t validate_trigger_payload(const utils::JsonPayload& payload)
{
    std::string version;
    std::string url;
    if (!payload.get_string("version", version))
    {
        return svc::result::kBadPayload;
    }
    if (payload.has("url") && !payload.get_string("url", url))
    {
        return svc::result::kBadPayload;
    }
    std::vector<uint8_t> body;
    if (!ota::build_ota_trigger_payload(version, url, body))
    {
        return svc::result::kBadPayload;
    }
    return svc::result::kOk;
}

int32_t validate_confirm_payload(const utils::JsonPayload& payload)
{
    std::string version;
    std::vector<uint8_t> body;
    if (!payload.get_string("version", version) || !ota::build_ota_confirm_payload(version, body))
    {
        return svc::result::kBadPayload;
    }
    return svc::result::kOk;
}

bool build_trigger_body(const std::string& text, std::vector<uint8_t>& body)
{
    utils::JsonPayload json;
    std::string version;
    std::string url;
    if (!json.parse(text) || !json.get_string("version", version))
    {
        return false;
    }
    json.get_string("url", url);
    if (!ota::build_ota_trigger_payload(version, url, body))
    {
        return false;
    }
    printLog_I("OTA_TRIGGER version=%s url=%s", version.c_str(), url.empty() ? "<default>" : url.c_str());
    return true;
}

bool build_confirm_body(const std::string& text, std::vector<uint8_t>& body)
{
    utils::JsonPayload json;
    std::string version;
    if (!json.parse(text) || !json.get_string("version", version) || !ota::build_ota_confirm_payload(version, body))
    {
        return false;
    }
    printLog_I("OTA_CONFIRM version=%s", version.c_str());
    return true;
}

bool build_request_body(int32_t id, const std::string& text, std::vector<uint8_t>& body)
{
    static const RequestBody kBuilders[] = {
        {svc::cmd::kOtaTrigger, build_trigger_body},
        {svc::cmd::kOtaConfirm, build_confirm_body},
    };
    for (size_t i = 0; i < sizeof(kBuilders) / sizeof(kBuilders[0]); ++i)
    {
        if (kBuilders[i].id == id)
        {
            return kBuilders[i].build(text, body);
        }
    }
    body.clear();
    return true;
}

std::string result_code_json(const char* result, uint8_t code, uint8_t last_known_code)
{
    utils::JsonPayload json;
    json.set("result", result);
    if (code > last_known_code)
    {
        json.set("code", static_cast<int32_t>(code));
    }
    return json.to_string();
}
}

OtaMgrSrv::OtaMgrSrv(const std::string& device)
    : ServiceBase(svc::name::kOta), device_(device), rx_running_(false), pending_cmd_(0), attempts_(0), token_(0),
      has_status_(false), last_status_()
{
}

OtaMgrSrv::~OtaMgrSrv()
{
    stop();
}

bool OtaMgrSrv::supports_command(int32_t id) const
{
    return id == svc::cmd::kOtaTrigger || id == svc::cmd::kOtaGetStatus || id == svc::cmd::kOtaConfirm ||
           id == svc::cmd::kOtaAbort;
}

int32_t OtaMgrSrv::validate_command(int32_t id, const utils::JsonPayload& payload)
{
    if (!uart_.is_open())
    {
        return svc::result::kNotReady;
    }
    if (id == svc::cmd::kOtaConfirm)
    {
        return validate_confirm_payload(payload);
    }
    if (id == svc::cmd::kOtaTrigger)
    {
        return validate_trigger_payload(payload);
    }
    return svc::result::kOk;
}

bool OtaMgrSrv::on_start()
{
    if (!uart_.open(device_))
    {
        printLog_E("UART %s unavailable, retry every %d ms", device_.c_str(), kUartReopenIntervalMs);
    }
    rx_running_ = true;
    try
    {
        rx_thread_ = std::thread(&OtaMgrSrv::rx_loop, this);
    }
    catch (const std::system_error& e)
    {
        printLog_E("Cannot start UART receive thread: %s", e.what());
        rx_running_ = false;
        uart_.close();
        return false;
    }
    return true;
}

void OtaMgrSrv::on_stop()
{
    {
        std::lock_guard<std::mutex> lock(stop_mutex_);
        rx_running_ = false;
    }
    stop_cv_.notify_all();
    if (rx_thread_.joinable())
    {
        rx_thread_.join();
    }
    uart_.close();
}

bool OtaMgrSrv::wait_for_stop(int timeout_ms)
{
    std::unique_lock<std::mutex> lock(stop_mutex_);
    return stop_cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms), [this]() { return !rx_running_; });
}

void OtaMgrSrv::rx_loop()
{
    printLog_I("UART receive thread started on %s", device_.c_str());
    ota::FrameParser parser;
    while (rx_running_)
    {
        if (ensure_uart_open(parser))
        {
            read_uart(parser);
        }
    }
    printLog_I("UART receive thread stopped");
}

bool OtaMgrSrv::ensure_uart_open(ota::FrameParser& parser)
{
    if (uart_.is_open())
    {
        return true;
    }
    if (wait_for_stop(kUartReopenIntervalMs) || !uart_.open(device_))
    {
        return false;
    }
    parser.reset();
    return true;
}

void OtaMgrSrv::read_uart(ota::FrameParser& parser)
{
    uint8_t buffer[kUartReadBufferSize];
    const int n = uart_.read(buffer, sizeof(buffer), kUartReadTimeoutMs);
    if (n < 0)
    {
        printLog_E("UART %s read error, closing it", device_.c_str());
        uart_.close();
        parser.reset();
        return;
    }
    if (n == 0)
    {
        return;
    }
    parser.push(buffer, static_cast<size_t>(n), monotonic_ms());
    post_parser_events(parser);
}

void OtaMgrSrv::post_parser_events(ota::FrameParser& parser)
{
    ota::Frame frame;
    for (ota::FrameParser::Result res = parser.next(frame); res != ota::FrameParser::Result::NONE;
         res = parser.next(frame))
    {
        if (res == ota::FrameParser::Result::FRAME)
        {
            post_internal(EV_UART_FRAME, frame.cmd, std::string(frame.payload.begin(), frame.payload.end()));
        }
        else if (res == ota::FrameParser::Result::CRC_ERROR)
        {
            printLog_W("Dropped frame cmd 0x%02X with bad CRC, searching its bytes for the next header",
                       parser.last_error_cmd());
            post_internal(EV_UART_CRC_ERROR, parser.last_error_cmd(), "");
        }
        else if (res == ota::FrameParser::Result::LEN_ERROR)
        {
            printLog_W("Dropped frame with LEN > %zu, searching its bytes for the next header", ota::kFrameMaxPayload);
        }
        else if (res == ota::FrameParser::Result::TIMEOUT)
        {
            printLog_W("Dropped partial frame cmd 0x%02X after %u ms without a byte", frame.cmd,
                       static_cast<unsigned>(ota::kFrameInterByteTimeoutMs));
        }
    }
}

void OtaMgrSrv::handle_command(const svc::CommandEvent& command)
{
    const int32_t id = command.get_message_id();
    if (id == svc::cmd::kOtaAbort)
    {
        abort_triggers();
        if (!write_frame(ota::kCmdOtaAbort, std::vector<uint8_t>()))
        {
            printLog_E("OTA_ABORT write failed");
        }
        pump_queue();
        return;
    }
    if (queue_.size() >= kMaxQueuedRequests)
    {
        respond(command, svc::result::kBusy, "");
        return;
    }
    queue_.push_back(std::make_shared<svc::CommandEvent>(command));
    pump_queue();
}

void OtaMgrSrv::abort_triggers()
{
    utils::JsonPayload json;
    json.set_bool("aborted", true);
    const std::string payload = json.to_string();
    if (pending_ != nullptr && pending_->get_message_id() == svc::cmd::kOtaTrigger)
    {
        printLog_W("OTA_ABORT cancels the pending OTA_TRIGGER seq %d after %d attempt(s)", pending_->seq, attempts_);
        finish_pending(svc::result::kNack, payload);
    }
    std::deque<std::shared_ptr<svc::CommandEvent>>::iterator it = queue_.begin();
    while (it != queue_.end())
    {
        if ((*it)->get_message_id() == svc::cmd::kOtaTrigger)
        {
            printLog_W("OTA_ABORT drops the queued OTA_TRIGGER seq %d", (*it)->seq);
            respond(**it, svc::result::kNack, payload);
            it = queue_.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void OtaMgrSrv::pump_queue()
{
    while (pending_ == nullptr && !queue_.empty())
    {
        std::shared_ptr<svc::CommandEvent> next = queue_.front();
        queue_.pop_front();
        start_request(next);
    }
}

void OtaMgrSrv::start_request(const std::shared_ptr<svc::CommandEvent>& request)
{
    const int32_t id = request->get_message_id();
    const uint8_t cmd = ota::cmd_from_binder_id(id);
    std::vector<uint8_t> body;
    std::vector<uint8_t> frame;
    if (!build_request_body(id, request->payload, body) || !ota::encode_frame(cmd, body, frame))
    {
        respond(*request, svc::result::kBadPayload, "");
        return;
    }
    pending_ = request;
    pending_cmd_ = cmd;
    pending_frame_ = frame;
    attempts_ = 0;
    if (!send_attempt())
    {
        finish_pending(svc::result::kIoError, "");
    }
}

bool OtaMgrSrv::send_attempt()
{
    ++attempts_;
    ++token_;
    if (!uart_.write(pending_frame_))
    {
        printLog_E("Write cmd 0x%02X failed (attempt %d)", pending_cmd_, attempts_);
        return false;
    }
    printLog_I("TX cmd 0x%02X attempt %d: %s", pending_cmd_, attempts_, bytes_to_hex(pending_frame_).c_str());
    post_internal(EV_RESPONSE_TIMEOUT, token_, "", ota::kResponseTimeoutMs);
    return true;
}

void OtaMgrSrv::finish_pending(int32_t result, const std::string& payload)
{
    cancel(EV_RESPONSE_TIMEOUT);
    std::shared_ptr<svc::CommandEvent> done = pending_;
    pending_.reset();
    pending_frame_.clear();
    if (done != nullptr)
    {
        respond(*done, result, payload);
    }
}

void OtaMgrSrv::handle_response_timeout(int32_t token)
{
    if (pending_ == nullptr || token != token_)
    {
        return;
    }
    if (attempts_ < 1 + ota::kMaxRetries)
    {
        printLog_W("No response to cmd 0x%02X after %d ms, retry %d/%d", pending_cmd_, ota::kResponseTimeoutMs,
                   attempts_, ota::kMaxRetries);
        if (!send_attempt())
        {
            finish_pending(svc::result::kIoError, "");
        }
    }
    else
    {
        printLog_E("Cmd 0x%02X timed out after %d attempts", pending_cmd_, attempts_);
        finish_pending(svc::result::kTimeout, timeout_payload());
    }
    pump_queue();
}

std::string OtaMgrSrv::timeout_payload() const
{
    utils::JsonPayload json;
    json.set("attempts", attempts_);
    if (pending_->get_message_id() == svc::cmd::kOtaGetStatus && has_status_)
    {
        json.set("cachedState", ota::state_to_string(last_status_.state));
        json.set("cachedProgress", static_cast<int32_t>(last_status_.progress));
        json.set("cachedErr", static_cast<int32_t>(last_status_.err));
        json.set("cachedErrName", ota::err_to_string(last_status_.err));
        json.set("cachedVersion", last_status_.version);
        json.set("cachedRole", last_status_.role);
    }
    return json.to_string();
}

void OtaMgrSrv::handle_internal_event(const utils::EventData& event)
{
    struct Route
    {
        int32_t id;
        InternalEventHandler handler;
    };
    static const Route kRoutes[] = {
        {EV_UART_FRAME, &OtaMgrSrv::on_uart_frame_event},
        {EV_RESPONSE_TIMEOUT, &OtaMgrSrv::on_response_timeout_event},
        {EV_UART_CRC_ERROR, &OtaMgrSrv::on_uart_crc_error_event},
    };
    for (size_t i = 0; i < sizeof(kRoutes) / sizeof(kRoutes[0]); ++i)
    {
        if (kRoutes[i].id == event.get_message_id())
        {
            (this->*kRoutes[i].handler)(event);
            return;
        }
    }
    ServiceBase::handle_internal_event(event);
}

void OtaMgrSrv::on_uart_frame_event(const utils::EventData& event)
{
    const std::vector<uint8_t> payload(event.payload.begin(), event.payload.end());
    handle_frame(static_cast<uint8_t>(event.seq), payload);
    pump_queue();
}

void OtaMgrSrv::on_response_timeout_event(const utils::EventData& event)
{
    handle_response_timeout(event.seq);
}

void OtaMgrSrv::on_uart_crc_error_event(const utils::EventData& event)
{
    const uint8_t cmd = static_cast<uint8_t>(event.seq);
    if (cmd != ota::kCmdNack)
    {
        send_nack(cmd, ota::kNackReasonBadCrc);
    }
}

void OtaMgrSrv::handle_frame(uint8_t cmd, const std::vector<uint8_t>& payload)
{
    printLog_I("RX cmd 0x%02X len %zu: %s", cmd, payload.size(), bytes_to_hex(payload).c_str());
    if (cmd == ota::kCmdMcuStatus)
    {
        handle_mcu_status(payload);
        return;
    }
    if (cmd == ota::kCmdNack)
    {
        handle_nack(payload);
        return;
    }
    if ((cmd & ota::kResponseFlag) != 0 && ota::is_request_cmd(static_cast<uint8_t>(cmd & ~ota::kResponseFlag)))
    {
        handle_response_frame(cmd, payload);
        return;
    }
    printLog_W("Unknown cmd 0x%02X", cmd);
    send_nack(cmd, ota::kNackReasonUnknownCmd);
}

void OtaMgrSrv::handle_response_frame(uint8_t cmd, const std::vector<uint8_t>& payload)
{
    struct Route
    {
        uint8_t cmd;
        ResponseHandler handler;
    };
    static const Route kRoutes[] = {
        {ota::kCmdOtaTriggerRsp, &OtaMgrSrv::handle_trigger_response},
        {ota::kCmdOtaConfirmRsp, &OtaMgrSrv::handle_confirm_response},
        {ota::kCmdGetStatusRsp, &OtaMgrSrv::handle_status_response},
    };
    if (pending_ == nullptr || cmd != static_cast<uint8_t>(pending_cmd_ | ota::kResponseFlag))
    {
        printLog_W("Unexpected response 0x%02X ignored", cmd);
        return;
    }
    for (size_t i = 0; i < sizeof(kRoutes) / sizeof(kRoutes[0]); ++i)
    {
        if (kRoutes[i].cmd == cmd)
        {
            (this->*kRoutes[i].handler)(payload);
            return;
        }
    }
    printLog_W("No handler for response 0x%02X", cmd);
    send_nack(cmd, ota::kNackReasonUnknownCmd);
}

void OtaMgrSrv::reject_empty_response(const char* name)
{
    printLog_W("Malformed %s response: empty payload", name);
    finish_pending(svc::result::kBadPayload, "");
}

void OtaMgrSrv::handle_trigger_response(const std::vector<uint8_t>& payload)
{
    if (payload.empty())
    {
        reject_empty_response("OTA_TRIGGER");
        return;
    }
    const uint8_t code = payload.front();
    const char* result = ota::trigger_result_to_string(code);
    printLog_I("OTA_TRIGGER answered %s", result);
    finish_pending(svc::result::kOk, result_code_json(result, code, ota::kTriggerBadParam));
}

void OtaMgrSrv::handle_confirm_response(const std::vector<uint8_t>& payload)
{
    if (payload.empty())
    {
        reject_empty_response("OTA_CONFIRM");
        return;
    }
    const uint8_t code = payload.front();
    const char* result = ota::confirm_result_to_string(code);
    printLog_I("OTA_CONFIRM answered %s(%u)", result, static_cast<unsigned>(code));
    finish_pending(svc::result::kOk, result_code_json(result, code, ota::kConfirmSelftestNotReady));
}

void OtaMgrSrv::handle_status_response(const std::vector<uint8_t>& payload)
{
    ota::McuStatus status;
    if (!ota::parse_mcu_status(payload, status))
    {
        printLog_W("Malformed GET_STATUS response, len %zu", payload.size());
        finish_pending(svc::result::kBadPayload, "");
        return;
    }
    last_status_ = status;
    has_status_ = true;
    printLog_I("GET_STATUS %s", ota::format_mcu_status(status).c_str());
    finish_pending(svc::result::kOk, status_to_json(status));
}

void OtaMgrSrv::handle_mcu_status(const std::vector<uint8_t>& payload)
{
    ota::McuStatus status;
    if (!ota::parse_mcu_status(payload, status))
    {
        printLog_W("Malformed MCU_STATUS payload, len %zu", payload.size());
        send_nack(ota::kCmdMcuStatus, ota::kNackReasonBadPayload);
        return;
    }
    printLog_I("MCU_STATUS %s", ota::format_mcu_status(status).c_str());
    last_status_ = status;
    has_status_ = true;
    notify_all(svc::cmd::kOtaMcuStatus, status_to_json(status));
}

void OtaMgrSrv::handle_nack(const std::vector<uint8_t>& payload)
{
    if (payload.empty())
    {
        printLog_W("NACK without payload ignored");
        return;
    }
    const uint8_t nacked_cmd = payload[kNackCmdIndex];
    const uint8_t reason = payload.size() > kNackReasonIndex ? payload[kNackReasonIndex] : kNackReasonMissing;
    if (pending_ == nullptr || nacked_cmd != pending_cmd_)
    {
        printLog_W("NACK for cmd 0x%02X reason 0x%02X without pending request", nacked_cmd, reason);
        return;
    }
    printLog_W("Cmd 0x%02X NACK reason 0x%02X (attempt %d)", nacked_cmd, reason, attempts_);
    utils::JsonPayload json;
    json.set("reason", static_cast<int32_t>(reason));
    finish_pending(svc::result::kNack, json.to_string());
}

bool OtaMgrSrv::write_frame(uint8_t cmd, const std::vector<uint8_t>& payload)
{
    std::vector<uint8_t> frame;
    if (!ota::encode_frame(cmd, payload, frame))
    {
        printLog_E("Payload too long for cmd 0x%02X", cmd);
        return false;
    }
    if (!uart_.write(frame))
    {
        return false;
    }
    printLog_I("TX cmd 0x%02X: %s", cmd, bytes_to_hex(frame).c_str());
    return true;
}

void OtaMgrSrv::send_nack(uint8_t cmd, uint8_t reason)
{
    if (!write_frame(ota::kCmdNack, ota::build_nack_payload(cmd, reason)))
    {
        printLog_E("Send NACK for cmd 0x%02X failed", cmd);
    }
}

std::string OtaMgrSrv::status_to_json(const ota::McuStatus& status)
{
    utils::JsonPayload json;
    json.set("state", ota::state_to_string(status.state));
    json.set("stateCode", static_cast<int32_t>(status.state));
    json.set("progress", static_cast<int32_t>(status.progress));
    json.set("err", static_cast<int32_t>(status.err));
    json.set("errCode", static_cast<int32_t>(status.err));
    json.set("errName", ota::err_to_string(status.err));
    json.set("version", status.version);
    json.set("role", status.role);
    return json.to_string();
}
