#include "OtaAdapter.h"
#include "JsonPayload.h"

namespace emergency_call
{
namespace
{
constexpr const char* kVersionField = "version";
constexpr const char* kUrlField = "url";
constexpr const char* kEmptyPayload = "{}";
}

OtaAdapter::OtaAdapter() : ServiceAdapter(svc::name::kOta, ADAPTER_OTA)
{
}

OtaAdapter& OtaAdapter::get_instance()
{
    static OtaAdapter instance;
    return instance;
}

int32_t OtaAdapter::trigger(const std::string& version, const std::string& url)
{
    utils::JsonPayload json;
    json.set(kVersionField, version);
    json.set(kUrlField, url);
    return request(svc::cmd::kOtaTrigger, json.to_string());
}

int32_t OtaAdapter::get_status()
{
    return request(svc::cmd::kOtaGetStatus, kEmptyPayload);
}

int32_t OtaAdapter::confirm(const std::string& version)
{
    utils::JsonPayload json;
    json.set(kVersionField, version);
    return request(svc::cmd::kOtaConfirm, json.to_string());
}

int32_t OtaAdapter::abort()
{
    return send_one_way(svc::cmd::kOtaAbort, kEmptyPayload);
}
}
