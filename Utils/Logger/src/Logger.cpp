#include "Logger.h"

#include <errno.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <mutex>

namespace utils
{

static const size_t kMaxMessageSize = 1000;

static char level_letter(LogState log_state)
{
    static const char kLetters[] = {'M', 'A', 'C', 'E', 'W', 'N', 'I', 'D'};
    if (log_state < LogState::EMERG || log_state > LogState::DEBUG)
    {
        return '?';
    }
    return kLetters[log_state];
}

static const std::string& process_name()
{
    static const std::string name = program_invocation_short_name ? program_invocation_short_name : "unknown";
    return name;
}

static long process_id()
{
    static const long pid = static_cast<long>(getpid());
    return pid;
}

static long thread_id()
{
    static thread_local long tid = static_cast<long>(syscall(SYS_gettid));
    return tid;
}

static std::once_flag syslog_once;
#ifdef _STD_LOG_
static std::mutex stdout_mutex;
#endif

void print_log(LogState log_state, const char* tag, const char* func_name, int line, std::string text, ...)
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

    std::string message = std::string("[") + level_letter(log_state) + "][" + process_name() + " " +
                          std::to_string(process_id()) + " , " + std::to_string(thread_id()) + "] [" + tag + "][" +
                          func_name + ":" + std::to_string(line) + "] " + message_body;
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
