#ifndef SERVICE_COMMAND_HANDLER_H
#define SERVICE_COMMAND_HANDLER_H

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ICommandHandler.h"

class ServiceClient;

using PayloadBuilder = std::function<bool(const std::vector<std::string>& args, std::string& payload)>;

class ServiceCommandHandler : public ICommandHandler
{
public:
    // Create a handler sending commands to service_name
    explicit ServiceCommandHandler(const std::string& service_name);
    // Destroy the handler
    virtual ~ServiceCommandHandler()
    {
    }
    // Return the command name (third token) of the raw command line
    std::string parse_command(std::string raw_input) override;
    // Return the arguments (from the fourth token) of the raw command line
    CommandArg parse_arg(std::string raw_input) override;
    // Run an alias or a numeric id with a JSON payload and wait for the response of a 3xx id
    CommandResult execute_command(std::string command, std::shared_ptr<CommandArg> arg) override;
    // Print the generic usage and every alias
    CommandResult display_help() override;

protected:
    // Add a friendly alias mapped to an id, its payload built from the arguments
    void add_alias(const std::string& name, int32_t id, const std::string& usage, const std::string& description,
                   const PayloadBuilder& builder);

private:
    struct Alias
    {
        std::string name;
        int32_t id;
        std::string usage;
        std::string description;
        PayloadBuilder builder;
    };

    // Run the alias with the arguments of arg, or print its usage when the first argument is help
    CommandResult execute_alias(const Alias& alias, std::shared_ptr<CommandArg> arg);
    // Run a numeric id with the arguments of arg joined as its payload
    CommandResult execute_raw_id(const std::string& command, std::shared_ptr<CommandArg> arg);
    // Send id with payload and fill arg with the outcome
    CommandResult run(int32_t id, const std::string& payload, std::shared_ptr<CommandArg> arg);
    // Wait for the response of the 3xx id sent with seq and fill arg with it
    CommandResult wait_for_response(ServiceClient& client, int32_t id, int32_t seq, std::shared_ptr<CommandArg> arg);

    std::string service_name_;
    std::vector<Alias> aliases_;
};

#endif
