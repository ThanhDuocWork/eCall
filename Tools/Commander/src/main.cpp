#include <unistd.h>

#include <cstdio>
#include <iostream>
#include <sstream>
#include <memory>
#include <cstdlib>
#include "ICommandHandler.h"
#include "CommanderHelper.h"
#include "CommandService.h"

int main(int argc, char* argv[])
{
    CommanderHelper helper;
    std::string raw_input = helper.str_raw(argc, argv);
    int exit_code = EXIT_SUCCESS;

    auto it = kServiceExecuteTable.find(helper.parse_service(raw_input));
    if (it != kServiceExecuteTable.end())
    {
        std::string command = it->second->parse_command(raw_input);
        std::shared_ptr<CommandArg> arg = std::make_shared<CommandArg>(it->second->parse_arg(raw_input));
        CommandResult result = it->second->execute_command(command, arg);
        helper.show_result(result, arg, command, it->second);
        if (result != CommandResult::OK && result != CommandResult::HELP)
        {
            exit_code = EXIT_FAILURE;
        }
    }
    else
    {
        std::cout << "Unknow: " << helper.parse_service(raw_input) << std::endl;
        exit_code = EXIT_FAILURE;
    }

    std::cout.flush();
    std::fflush(stdout);
    _exit(exit_code);
}
