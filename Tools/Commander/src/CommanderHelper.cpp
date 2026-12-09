#include "CommanderHelper.h"
#include "ServiceDef.h"

namespace
{
const size_t kServiceTokenIndex = 1;
const char* const kSeparatorLine = "=============================";
}

std::string CommanderHelper::str_raw(int argc, char* argv[])
{
    std::string str;
    for (int i = 0; i < argc; i++)
    {
        str += argv[i];
        str += " ";
    }
    return str;
}

std::string CommanderHelper::parse_service(std::string input)
{
    std::istringstream iss(input);
    std::vector<std::string> tokens;
    std::string token;
    std::string service;
    while (iss >> token)
    {
        tokens.push_back(token);
    }
    if (tokens.size() > kServiceTokenIndex)
    {
        service = tokens.at(kServiceTokenIndex);
    }
    return service;
}

bool CommanderHelper::print_result_line(const CommandResult& result, const std::shared_ptr<CommandArg> arg)
{
    switch (result)
    {
    case CommandResult::OK:
        std::cout << "Result: OK" << std::endl;
        return false;
    case CommandResult::INVALID_INPUT_ARG:
        std::cout << "Result: Invalid argument" << std::endl;
        return true;
    case CommandResult::SERVICE_NOT_FOUND:
        std::cout << "Result: Service not found" << std::endl;
        return false;
    case CommandResult::SEND_FAILED:
        std::cout << "Result: Binder transaction failed" << std::endl;
        return false;
    case CommandResult::REJECTED:
    case CommandResult::REMOTE_ERROR:
        std::cout << "Result: " << svc::result_to_string(arg->result_code) << " (" << arg->result_code << ")"
                  << std::endl;
        return false;
    case CommandResult::NO_RESPONSE:
        std::cout << "Result: No response from service" << std::endl;
        return false;
    case CommandResult::NG:
        std::cout << "Result: NG" << std::endl;
        return false;
    default:
        std::cout << "Result: UNKNOWN" << std::endl;
        return false;
    }
}

void CommanderHelper::show_result(const CommandResult& result, const std::shared_ptr<CommandArg> arg,
                                  const std::string& command, const std::shared_ptr<ICommandHandler> command_handler)
{
    if (command == "" || result == CommandResult::INVALID_INPUT_COMMAND)
    {
        std::cout << "Unknow command: " << command << std::endl;
        command_handler->display_help();
        return;
    }
    if (result == CommandResult::HELP)
    {
        return;
    }

    std::cout << kSeparatorLine << std::endl;
    std::cout << "Command: " << command << std::endl;
    if (print_result_line(result, arg))
    {
        command_handler->display_help();
    }
    if (!arg->message.empty())
    {
        std::cout << "Detail: " << arg->message << std::endl;
    }
    if (!arg->payload.empty())
    {
        std::cout << "Payload: " << arg->payload << std::endl;
    }
    std::cout << kSeparatorLine << std::endl;
}
