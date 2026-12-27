#include <unistd.h>

#include <cstdio>
#include <iostream>

#include "ECallApp.h"

namespace
{
const char* const kLogTag = "Main";
}

int main(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    printLog_I("Start ECall Application");
    utils::ApplicationBase* ecall_application = utils::ApplicationBase::create_application(new ECallApp());
    int exit_code = ecall_application->run();
    printLog_I("ECall Application exits with %d", exit_code);
    std::cout.flush();
    std::fflush(stdout);
    _exit(exit_code);
}
