#include "HMIMgrSrvCommandHandler.h"
#include "JsonPayload.h"
#include "ServiceDef.h"

HMIMgrSrvCommandHandler::HMIMgrSrvCommandHandler() : ServiceCommandHandler(svc::name::kHmi)
{
    add_alias("setLedPattern", svc::cmd::kHmiSetLedPattern, "setLedPattern <pattern>",
              "Request a LED pattern (no response)",
              [](const std::vector<std::string>& args, std::string& payload) -> bool
              {
                  if (args.size() != 1)
                  {
                      return false;
                  }
                  utils::JsonPayload json;
                  json.set("pattern", args[0]);
                  payload = json.to_string();
                  return true;
              });
}
