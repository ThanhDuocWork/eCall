#ifndef I_COMMAND_HANDLER
#define I_COMMAND_HANDLER
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include <map>

enum class CommandResult : uint32_t
{
    OK = 0,
    NG,
    INVALID_INPUT_COMMAND,
    INVALID_INPUT_ARG,
    SERVICE_NOT_FOUND,
    SEND_FAILED,
    REJECTED,
    REMOTE_ERROR,
    NO_RESPONSE,
    HELP,
    UNKNOWN
};

class CommandArg
{
public:
    // Create empty arguments
    CommandArg() : result_code(0)
    {
    }
    std::vector<std::string> args;
    int32_t result_code;
    std::string payload;
    std::string message;
};

class ICommandHandler
{
public:
    // Destroy the handler
    virtual ~ICommandHandler()
    {
    }
    // Return the command name (third token) of the raw command line
    virtual std::string parse_command(std::string raw_input) = 0;
    // Return the arguments (from the fourth token) of the raw command line
    virtual CommandArg parse_arg(std::string raw_input) = 0;
    // Run the command and fill arg with the result code, payload and message
    virtual CommandResult execute_command(std::string command, std::shared_ptr<CommandArg> arg) = 0;
    // Print the usage of the service commands
    virtual CommandResult display_help() = 0;
};

#endif
