#include "Logger.h"

#include <mutex>

namespace utils
{

static const size_t kMaxMessageSize = 1000;

static const std::map<LogState, std::string> kLogStateTags = {
    {LogState::ALERT, "[ALERT]"},   {LogState::CRIT, "[CRIT]"},      {LogState::DEBUG, "[DEBUG]"},
    {LogState::EMERG, "[EMERG]"},   {LogState::ERR, "[ERR]"},        {LogState::INFO, "[INFO]"},
    {LogState::NOTICE, "[NOTICE]"}, {LogState::WARNING, "[WARNING]"}};

static std::once_flag syslog_once;
#ifdef _STD_LOG_
static std::mutex stdout_mutex;
#endif

static std::string file_name_of(const std::string& path_source)
{
    size_t pos = path_source.find_last_of("/");
    if (pos == std::string::npos)
    {
        return path_source;
    }
    return path_source.substr(pos + 1);
}

void print_log(LogState log_state, std::string path_source, std::string func_name, int line, std::string text, ...)
{
    std::string message_body;
    char buffer[kMaxMessageSize];
    va_list args;
    va_start(args, text);
    int num_chars = vsnprintf(buffer, sizeof(buffer), text.c_str(), args);
    va_end(args);
    if (num_chars >= 0)
    {
        message_body = buffer;
    }
    else
    {
        message_body = "Error formatting string";
    }

    const std::string& state = kLogStateTags.find(log_state)->second;
    std::string message = state + "[" + file_name_of(path_source) + ":" + func_name + "()" + ":" +
                          std::to_string(line) + "] " + message_body;
#ifdef _STD_LOG_
    {
        std::lock_guard<std::mutex> lock(stdout_mutex);
        std::cout << message << std::endl;
    }
#endif
    std::call_once(syslog_once, []() { openlog("eCall", LOG_CONS | LOG_PID | LOG_NDELAY, LOG_LOCAL0); });
    syslog(log_state, "%s", message.c_str());
}

}
