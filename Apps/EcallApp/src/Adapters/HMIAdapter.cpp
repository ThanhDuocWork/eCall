#include "HMIAdapter.h"
#include "JsonPayload.h"

namespace emergency_call
{
namespace
{
constexpr const char* kPatternField = "pattern";
}

HMIAdapter::HMIAdapter() : ServiceAdapter(svc::name::kHmi, ADAPTER_HMI)
{
}

HMIAdapter& HMIAdapter::get_instance()
{
    static HMIAdapter instance;
    return instance;
}

int32_t HMIAdapter::request_led_pattern(const std::string& pattern)
{
    utils::JsonPayload json;
    json.set(kPatternField, pattern);
    return send_one_way(svc::cmd::kHmiSetLedPattern, json.to_string());
}
}
