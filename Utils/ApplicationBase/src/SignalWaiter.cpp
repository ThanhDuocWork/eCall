#include "SignalWaiter.h"

#include <cerrno>
#include <cstring>
#include <pthread.h>

#include "Logger.h"

namespace
{
const char* const kLogTag = "SignalWaiter";
}

namespace utils
{

bool block_termination_signals(sigset_t& set)
{
    sigemptyset(&set);
    sigaddset(&set, SIGINT);
    sigaddset(&set, SIGTERM);
    int ret = pthread_sigmask(SIG_BLOCK, &set, nullptr);
    if (ret != 0)
    {
        printLog_E("pthread_sigmask failed: %s", strerror(ret));
        return false;
    }
    return true;
}

int wait_termination_signal(const sigset_t& set)
{
    while (true)
    {
        int sig = 0;
        int ret = sigwait(&set, &sig);
        if (ret == 0)
        {
            return sig;
        }
        if (ret != EINTR)
        {
            printLog_E("sigwait failed: %s", strerror(ret));
            return -1;
        }
    }
}

}
