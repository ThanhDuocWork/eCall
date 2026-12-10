#ifndef _SIGNAL_WAITER_H_
#define _SIGNAL_WAITER_H_

#include <csignal>

namespace utils
{

// Block SIGINT and SIGTERM in the calling thread (and threads created after), fill set, false on failure
bool block_termination_signals(sigset_t& set);

// Wait synchronously until a signal of set is pending, returns its number or -1 on error
int wait_termination_signal(const sigset_t& set);

}

#endif
