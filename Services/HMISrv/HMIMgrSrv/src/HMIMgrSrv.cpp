#include "HMIMgrSrv.h"

#include <poll.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <system_error>

namespace
{
const char* const kLogTag = "HMIMgrSrv";
}

namespace
{
const int kStdinPollTimeoutMs = 200;
const size_t kStdinBufferSize = 256;
const char* const kBlankCharacters = " \t\r";
}

HMIMgrSrv::HMIMgrSrv() : ServiceBase(svc::name::kHmi), input_running_(false)
{
}

HMIMgrSrv::~HMIMgrSrv()
{
    stop();
}

bool HMIMgrSrv::supports_command(int32_t id) const
{
    return id == svc::cmd::kHmiSetLedPattern;
}

int32_t HMIMgrSrv::validate_command(int32_t id, const utils::JsonPayload& payload)
{
    if (id == svc::cmd::kHmiSetLedPattern)
    {
        std::string pattern;
        if (!payload.get_string("pattern", pattern))
        {
            return svc::result::kBadPayload;
        }
    }
    return svc::result::kOk;
}

void HMIMgrSrv::handle_command(const svc::CommandEvent& command)
{
    utils::JsonPayload json;
    std::string pattern;
    if (!json.parse(command.payload) || !json.get_string("pattern", pattern))
    {
        printLog_W("HMI_SET_LED_PATTERN without pattern ignored");
        return;
    }
    printLog_I("Request LED pattern: %s", pattern.c_str());
}

void HMIMgrSrv::handle_internal_event(const utils::EventData& event)
{
    if (event.get_message_id() != EV_KEY_READ)
    {
        ServiceBase::handle_internal_event(event);
        return;
    }
    utils::JsonPayload json;
    json.set("key", event.payload);
    notify_all(svc::cmd::kHmiKey, json.to_string());
}

bool HMIMgrSrv::on_start()
{
    input_running_ = true;
    try
    {
        input_thread_ = std::thread(&HMIMgrSrv::input_loop, this);
    }
    catch (const std::system_error& e)
    {
        printLog_E("Cannot start stdin thread: %s", e.what());
        input_running_ = false;
        return false;
    }
    return true;
}

void HMIMgrSrv::on_stop()
{
    input_running_ = false;
    if (input_thread_.joinable())
    {
        input_thread_.join();
    }
}

void HMIMgrSrv::post_line(const std::string& line)
{
    const size_t first = line.find_first_not_of(kBlankCharacters);
    if (first == std::string::npos)
    {
        return;
    }
    const size_t last = line.find_last_not_of(kBlankCharacters);
    const std::string key = line.substr(first, last - first + 1);
    printLog_I("Key: %s", key.c_str());
    post_internal(EV_KEY_READ, 0, key);
}

void HMIMgrSrv::post_complete_lines(std::string& pending)
{
    size_t pos = 0;
    while ((pos = pending.find('\n')) != std::string::npos)
    {
        post_line(pending.substr(0, pos));
        pending.erase(0, pos + 1);
    }
}

HMIMgrSrv::InputStatus HMIMgrSrv::wait_for_input()
{
    struct pollfd pfd;
    pfd.fd = STDIN_FILENO;
    pfd.events = POLLIN;
    pfd.revents = 0;
    int ret = poll(&pfd, 1, kStdinPollTimeoutMs);
    if (ret == 0 || (ret < 0 && errno == EINTR))
    {
        return INPUT_RETRY;
    }
    if (ret < 0)
    {
        printLog_E("poll stdin failed: %s", strerror(errno));
        return INPUT_STOP;
    }
    if ((pfd.revents & (POLLIN | POLLHUP)) == 0)
    {
        printLog_E("stdin error event 0x%x", pfd.revents);
        return INPUT_STOP;
    }
    return INPUT_READY;
}

HMIMgrSrv::InputStatus HMIMgrSrv::read_input(std::string& pending)
{
    char buffer[kStdinBufferSize];
    ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
    if (count < 0)
    {
        if (errno == EINTR || errno == EAGAIN)
        {
            return INPUT_RETRY;
        }
        printLog_E("read stdin failed: %s", strerror(errno));
        return INPUT_STOP;
    }
    if (count == 0)
    {
        post_line(pending);
        printLog_I("stdin closed, no more keys");
        return INPUT_STOP;
    }
    pending.append(buffer, static_cast<size_t>(count));
    post_complete_lines(pending);
    return INPUT_READY;
}

void HMIMgrSrv::input_loop()
{
    printLog_I("HMI stdin thread started, type a key then Enter (s: SOS, c: cancel, h: hang up)");
    std::string pending;
    while (input_running_)
    {
        InputStatus status = wait_for_input();
        if (status == INPUT_READY)
        {
            status = read_input(pending);
        }
        if (status == INPUT_STOP)
        {
            break;
        }
    }
    printLog_I("HMI stdin thread stopped");
}
