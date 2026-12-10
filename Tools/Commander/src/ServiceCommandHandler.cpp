#include "ServiceCommandHandler.h"

#include <cstdlib>
#include <sstream>

#include "ServiceClient.h"
#include "ServiceDef.h"

namespace
{
const int kResponseWaitMs = 3000;
const size_t kMaxIdDigits = 4;
const size_t kCommandTokenIndex = 2;
const size_t kFirstArgTokenIndex = 3;

std::vector<std::string> split_tokens(const std::string& text)
{
    std::istringstream iss(text);
    std::vector<std::string> tokens;
    std::string token;
    while (iss >> token)
    {
        tokens.push_back(token);
    }
    return tokens;
}

bool parse_id(const std::string& text, int32_t& id)
{
    if (text.empty() || text.size() > kMaxIdDigits)
    {
        return false;
    }
    for (size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] < '0' || text[i] > '9')
        {
            return false;
        }
    }
    id = static_cast<int32_t>(std::atoi(text.c_str()));
    return true;
}
}

ServiceCommandHandler::ServiceCommandHandler(const std::string& service_name) : service_name_(service_name)
{
}

void ServiceCommandHandler::add_alias(const std::string& name, int32_t id, const std::string& usage,
                                      const std::string& description, const PayloadBuilder& builder)
{
    Alias alias;
    alias.name = name;
    alias.id = id;
    alias.usage = usage;
    alias.description = description;
    alias.builder = builder;
    aliases_.push_back(alias);
}

std::string ServiceCommandHandler::parse_command(std::string raw_input)
{
    std::vector<std::string> tokens = split_tokens(raw_input);
    return tokens.size() > kCommandTokenIndex ? tokens[kCommandTokenIndex] : std::string("");
}

CommandArg ServiceCommandHandler::parse_arg(std::string raw_input)
{
    CommandArg arg;
    std::vector<std::string> tokens = split_tokens(raw_input);
    for (size_t i = kFirstArgTokenIndex; i < tokens.size(); ++i)
    {
        arg.args.push_back(tokens[i]);
    }
    return arg;
}

CommandResult ServiceCommandHandler::execute_command(std::string command, std::shared_ptr<CommandArg> arg)
{
    if (command == "help")
    {
        display_help();
        return CommandResult::HELP;
    }
    for (size_t i = 0; i < aliases_.size(); ++i)
    {
        if (aliases_[i].name == command)
        {
            return execute_alias(aliases_[i], arg);
        }
    }
    return execute_raw_id(command, arg);
}

CommandResult ServiceCommandHandler::execute_alias(const Alias& alias, std::shared_ptr<CommandArg> arg)
{
    if (!arg->args.empty() && arg->args.at(0) == "help")
    {
        std::cout << alias.usage << " : " << alias.description << std::endl;
        return CommandResult::HELP;
    }
    std::string payload;
    if (!alias.builder(arg->args, payload))
    {
        arg->message = "usage: " + alias.usage;
        return CommandResult::INVALID_INPUT_ARG;
    }
    return run(alias.id, payload, arg);
}

CommandResult ServiceCommandHandler::execute_raw_id(const std::string& command, std::shared_ptr<CommandArg> arg)
{
    int32_t id = 0;
    if (!parse_id(command, id))
    {
        return CommandResult::INVALID_INPUT_COMMAND;
    }
    std::string payload;
    for (size_t i = 0; i < arg->args.size(); ++i)
    {
        if (i != 0)
        {
            payload += " ";
        }
        payload += arg->args[i];
    }
    return run(id, payload, arg);
}

CommandResult ServiceCommandHandler::run(int32_t id, const std::string& payload, std::shared_ptr<CommandArg> arg)
{
    ServiceClient client;
    if (!client.connect(service_name_))
    {
        arg->message = "Service " + service_name_ + " not found";
        return CommandResult::SERVICE_NOT_FOUND;
    }
    std::cout << "Send " << svc::command_to_string(id) << "(" << id << ") "
              << (payload.empty() ? std::string("{}") : payload) << std::endl;
    int32_t ret = 0;
    if (!client.send(id, payload, ret))
    {
        return CommandResult::SEND_FAILED;
    }
    if (ret < 0)
    {
        arg->result_code = ret;
        arg->message = "rejected by " + service_name_;
        return CommandResult::REJECTED;
    }
    if (!svc::is_request(id))
    {
        arg->result_code = svc::result::kOk;
        return CommandResult::OK;
    }
    return wait_for_response(client, id, ret, arg);
}

CommandResult ServiceCommandHandler::wait_for_response(ServiceClient& client, int32_t id, int32_t seq,
                                                       std::shared_ptr<CommandArg> arg)
{
    ServiceClient::Response response;
    if (!client.wait_response(id, seq, kResponseWaitMs, response))
    {
        arg->result_code = svc::result::kTimeout;
        arg->message =
            "no response for seq " + std::to_string(seq) + " within " + std::to_string(kResponseWaitMs) + " ms";
        return CommandResult::NO_RESPONSE;
    }
    arg->result_code = response.result;
    arg->payload = response.payload;
    return response.result == svc::result::kOk ? CommandResult::OK : CommandResult::REMOTE_ERROR;
}

CommandResult ServiceCommandHandler::display_help()
{
    std::cerr << "Usage: commander [APP_NAME/SERIVCE_NAME] [COMMAND_NAME] [ARG1] [ARG2] ..." << std::endl;
    std::cerr << "       commander " << service_name_ << " <id> '<json>'" << std::endl;
    std::cerr << "Options:" << std::endl;
    std::cerr << "   [APP_NAME/SERIVCE_NAME]    :   " << service_name_ << std::endl;
    for (size_t i = 0; i < aliases_.size(); ++i)
    {
        std::cerr << "   " << aliases_[i].usage << "   :   " << aliases_[i].description << " (id " << aliases_[i].id
                  << ")" << std::endl;
    }
    std::cerr << "   <COMMAND_NAME> help        :   print the usage of one command" << std::endl;
    return CommandResult::OK;
}
