#ifndef _UTILS_H_
#define _UTILS_H_
#include <iostream>
#include "utils/String16.h"
#include "utils/String8.h"

namespace utils
{

// Convert an android::String16 to a UTF-8 std::string
std::string to_std_string(android::String16 text);

}

#endif
