#ifndef COMMANDER_HEPLER
#define COMMANDER_HEPLER
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "ICommandHandler.h"

class CommanderHelper
{
public:
    // Join argv into one space separated string
    std::string str_raw(int argc, char* argv[]);
    // Return the service name (second token) of the raw command line
    std::string parse_service(std::string input);
    // Print the outcome of a command for any service
    void show_result(const CommandResult& result, const std::shared_ptr<CommandArg> arg, const std::string& command,
                     const std::shared_ptr<ICommandHandler> command_handler);

private:
    // Print the result line of result, returns true when the usage must be printed after it
    bool print_result_line(const CommandResult& result, const std::shared_ptr<CommandArg> arg);
};

#endif
