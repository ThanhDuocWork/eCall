#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <unistd.h>

namespace utils
{

enum GpioValue
{
    LOW,
    HIGH
};

enum GpioDirection
{
    INPUT,
    OUTPUT
};

class GpioRaspberryPi
{
public:
    GpioRaspberryPi() = delete;
    // Destroy the handle without unexporting the pin
    ~GpioRaspberryPi() = default;
    // Export the GPIO pin gpio_id through sysfs, exit the process on failure
    GpioRaspberryPi(int gpio_id);
    // Unexport the GPIO pin through sysfs, exit the process on failure
    void unexport_gpio();
    // Set the pin direction, false when the sysfs direction file cannot be written
    bool set_direction(GpioDirection direction);
    // Write the pin value, false when the value file cannot be written, exit the process when the pin is an input
    bool set_value(GpioValue value);
    // Read the pin value, the last value read when the value file cannot be read, exit the process when the pin is an output
    GpioValue get_value();

private:
    // Write the pin number into a sysfs control file such as export or unexport, exit the process on failure
    void write_pin_number(const std::string& control_path, const char* action);
    // Read one integer from the value file, false on failure
    bool read_value_file(int& number);
    // Log the first failure and the recovery of a value file access, failed holds the previous state
    void track_io_state(bool ok, bool& failed, const char* action);

    int gpio_id_;
    GpioDirection direction_;
    std::string value_path_;
    GpioValue last_value_;
    bool read_failed_;
    bool write_failed_;
};

}
