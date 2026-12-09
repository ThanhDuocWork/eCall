#include "Utils.h"

namespace utils
{

std::string to_std_string(android::String16 text)
{
    return std::string(android::String8(text).string());
}

}
