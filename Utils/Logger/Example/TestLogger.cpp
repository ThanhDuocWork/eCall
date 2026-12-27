#include "../inc/Logger.h"

namespace
{
const char* const kLogTag = "TestLogger";
}

void test_print()
{
    printLog_E("print log with message in line here with char: %s", "Test Char");
}

int main()
{
    test_print();

    printLog_I("print log with message in line here with %g and double: %X and int: %d", 0.000001, 10, 10);
    printLog_A("This is an alert message: %s", "Alert!");
    printLog_D("This is a debug message");
    return 0;
}
