#ifndef _LOGGER_H_
#define _LOGGER_H_

#include <iostream>
#include <syslog.h>
#include <string>
#include <map>
#include <memory>
#include <cstdarg>
#include <sstream>
#include <iomanip>

#define printLog_A(...) ::utils::print_log(::utils::LogState::ALERT, __FILE__, __func__, __LINE__, __VA_ARGS__)
#define printLog_C(...) ::utils::print_log(::utils::LogState::CRIT, __FILE__, __func__, __LINE__, __VA_ARGS__)
#define printLog_E(...) ::utils::print_log(::utils::LogState::ERR, __FILE__, __func__, __LINE__, __VA_ARGS__)
#define printLog_EM(...) ::utils::print_log(::utils::LogState::EMERG, __FILE__, __func__, __LINE__, __VA_ARGS__)
#define printLog_W(...) ::utils::print_log(::utils::LogState::WARNING, __FILE__, __func__, __LINE__, __VA_ARGS__)
#define printLog_N(...) ::utils::print_log(::utils::LogState::NOTICE, __FILE__, __func__, __LINE__, __VA_ARGS__)
#define printLog_I(...) ::utils::print_log(::utils::LogState::INFO, __FILE__, __func__, __LINE__, __VA_ARGS__)
#define printLog_D(...) ::utils::print_log(::utils::LogState::DEBUG, __FILE__, __func__, __LINE__, __VA_ARGS__)

namespace utils
{

enum LogState
{
    EMERG = 0,
    ALERT,
    CRIT,
    ERR,
    WARNING,
    NOTICE,
    INFO,
    DEBUG
};

// Format a printf-style message with its source location and send it to syslog (and stdout with _STD_LOG_)
void print_log(LogState log_state, std::string path_source, std::string func_name, int line, std::string text, ...);

}

#endif
