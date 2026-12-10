#include "JsonPayload.h"

#include <json-c/json.h>

namespace utils
{

JsonPayload::JsonPayload() : root_(json_object_new_object())
{
}

JsonPayload::~JsonPayload()
{
    if (root_ != nullptr)
    {
        json_object_put(root_);
    }
}

bool JsonPayload::parse(const std::string& text)
{
    struct json_object* parsed = nullptr;
    if (text.empty())
    {
        parsed = json_object_new_object();
    }
    else
    {
        parsed = json_tokener_parse(text.c_str());
    }
    if (parsed == nullptr)
    {
        return false;
    }
    if (!json_object_is_type(parsed, json_type_object))
    {
        json_object_put(parsed);
        return false;
    }
    if (root_ != nullptr)
    {
        json_object_put(root_);
    }
    root_ = parsed;
    return true;
}

bool JsonPayload::has(const std::string& key) const
{
    if (root_ == nullptr)
    {
        return false;
    }
    struct json_object* value = nullptr;
    return json_object_object_get_ex(root_, key.c_str(), &value) != 0;
}

bool JsonPayload::get_string(const std::string& key, std::string& out) const
{
    if (root_ == nullptr)
    {
        return false;
    }
    struct json_object* value = nullptr;
    if (!json_object_object_get_ex(root_, key.c_str(), &value) || !json_object_is_type(value, json_type_string))
    {
        return false;
    }
    const char* text = json_object_get_string(value);
    out.assign(text != nullptr ? text : "");
    return true;
}

bool JsonPayload::get_int(const std::string& key, int32_t& out) const
{
    if (root_ == nullptr)
    {
        return false;
    }
    struct json_object* value = nullptr;
    if (!json_object_object_get_ex(root_, key.c_str(), &value) || !json_object_is_type(value, json_type_int))
    {
        return false;
    }
    out = json_object_get_int(value);
    return true;
}

void JsonPayload::set(const std::string& key, const std::string& value)
{
    if (root_ != nullptr)
    {
        json_object_object_add(root_, key.c_str(),
                               json_object_new_string_len(value.c_str(), static_cast<int>(value.size())));
    }
}

void JsonPayload::set(const std::string& key, const char* value)
{
    set(key, std::string(value != nullptr ? value : ""));
}

void JsonPayload::set(const std::string& key, int32_t value)
{
    if (root_ != nullptr)
    {
        json_object_object_add(root_, key.c_str(), json_object_new_int(value));
    }
}

void JsonPayload::set_bool(const std::string& key, bool value)
{
    if (root_ != nullptr)
    {
        json_object_object_add(root_, key.c_str(), json_object_new_boolean(value ? 1 : 0));
    }
}

std::string JsonPayload::to_string() const
{
    if (root_ == nullptr)
    {
        return "{}";
    }
    const char* text = json_object_to_json_string_ext(root_, JSON_C_TO_STRING_PLAIN);
    return std::string(text != nullptr ? text : "{}");
}

}
