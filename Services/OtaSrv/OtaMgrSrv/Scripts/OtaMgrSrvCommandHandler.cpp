#include "OtaMgrSrvCommandHandler.h"
#include "JsonPayload.h"
#include "ServiceDef.h"

namespace
{
const size_t kTriggerMaxArgCount = 2;
const size_t kVersionArgIndex = 0;
const size_t kUrlArgIndex = 1;

bool build_trigger(const std::vector<std::string>& args, std::string& payload)
{
    if (args.empty() || args.size() > kTriggerMaxArgCount)
    {
        return false;
    }
    utils::JsonPayload json;
    json.set("version", args[kVersionArgIndex]);
    json.set("url", args.size() > kUrlArgIndex ? args[kUrlArgIndex] : std::string(""));
    payload = json.to_string();
    return true;
}

bool build_confirm(const std::vector<std::string>& args, std::string& payload)
{
    if (args.size() != 1)
    {
        return false;
    }
    utils::JsonPayload json;
    json.set("version", args[kVersionArgIndex]);
    payload = json.to_string();
    return true;
}

bool build_no_args(const std::vector<std::string>& args, std::string& payload)
{
    payload = "{}";
    return args.empty();
}
}

OtaMgrSrvCommandHandler::OtaMgrSrvCommandHandler() : ServiceCommandHandler(svc::name::kOta)
{
    add_alias("otaTrigger", svc::cmd::kOtaTrigger, "otaTrigger <version> [manifest_url]",
              "Send OTA_TRIGGER to the MCU (empty url = MCU default)", build_trigger);
    add_alias("getStatus", svc::cmd::kOtaGetStatus, "getStatus", "Ask the MCU for its OTA status", build_no_args);
    add_alias("otaConfirm", svc::cmd::kOtaConfirm, "otaConfirm <version>",
              "Send OTA_CONFIRM to the MCU to commit the trial image of version", build_confirm);
    add_alias("otaAbort", svc::cmd::kOtaAbort, "otaAbort", "Send OTA_ABORT to the MCU (no response)", build_no_args);
}
