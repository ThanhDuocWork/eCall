#ifndef _JSON_PAYLOAD_H_
#define _JSON_PAYLOAD_H_

#include <cstdint>
#include <string>

struct json_object;

namespace utils
{

class JsonPayload
{
public:
    // Create an empty JSON object
    JsonPayload();
    // Release the JSON object
    ~JsonPayload();
    JsonPayload(const JsonPayload&) = delete;
    JsonPayload& operator=(const JsonPayload&) = delete;
    // Parse text as a JSON object, an empty text gives an empty object, false if it is not an object
    bool parse(const std::string& text);
    // Return true when the key exists
    bool has(const std::string& key) const;
    // Read a string value, false if the key is missing or not a string
    bool get_string(const std::string& key, std::string& out) const;
    // Read an integer value, false if the key is missing or not an integer
    bool get_int(const std::string& key, int32_t& out) const;
    // Set a string value
    void set(const std::string& key, const std::string& value);
    // Set a string value from a C string
    void set(const std::string& key, const char* value);
    // Set an integer value
    void set(const std::string& key, int32_t value);
    // Set a boolean value
    void set_bool(const std::string& key, bool value);
    // Serialize the object as compact JSON text
    std::string to_string() const;

private:
    struct json_object* root_;
};

}

#endif
