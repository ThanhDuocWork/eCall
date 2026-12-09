#include "../inc/Button.h"

using utils::Button;
using utils::GpioValue;

class TestButton : public Button
{
public:
    TestButton() = delete;
    TestButton(int64_t pin_button, int64_t time_short = 200, int64_t time_long = 2000, int64_t time_stuck = 5000)
        : Button(pin_button, time_short, time_long, time_stuck)
    {
    }

    ~TestButton() = default;

    void press() override
    {
        std::cout << "Hello from TestButton press Event" << std::endl;
    }

    void release() override
    {
        std::cout << "Hello from TestButton Release Event" << std::endl;
    }

    void short_press() override
    {
        std::cout << "Hello from TestButton Short Press Event" << std::endl;
    }

    void long_press() override
    {
        std::cout << "Hello from TestButton Long Press Event" << std::endl;
    }

    void stuck() override
    {
        std::cout << "Hello from TestButton Stuck Press Event" << std::endl;
    }
};

int main()
{
    TestButton test_button(23);

    bool test_pull = test_button.pull_up_down_control(GpioValue::HIGH);
    std::cout << "return pull: " << test_pull << std::endl;

    test_button.start_handle();

    while (1)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        std::cout << "Main run" << std::endl;
    }

    return 0;
}
