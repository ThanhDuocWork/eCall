#include "gpioRaspberryPi.h"

#include "Logger.h"

namespace
{
const char* const kLogTag = "gpioRaspberryPi";
}

namespace utils
{

static const char* const kGpioSysfsRoot = "/sys/class/gpio/";
static const char* const kGpioExportPath = "/sys/class/gpio/export";
static const char* const kGpioUnexportPath = "/sys/class/gpio/unexport";
static const useconds_t kSysfsSettleUs = 1000;

GpioRaspberryPi::GpioRaspberryPi(int gpio_id)
    : gpio_id_(gpio_id), direction_(GpioDirection::INPUT), last_value_(GpioValue::LOW), read_failed_(false),
      write_failed_(false)
{
    value_path_ = std::string(kGpioSysfsRoot) + "gpio" + std::to_string(gpio_id_) + "/value";
    write_pin_number(kGpioExportPath, "Export");
}

void GpioRaspberryPi::unexport_gpio()
{
    write_pin_number(kGpioUnexportPath, "Unexport");
}

void GpioRaspberryPi::write_pin_number(const std::string& control_path, const char* action)
{
    printLog_D("%s gpio%d through %s", action, gpio_id_, control_path.c_str());
    FILE* file = fopen(control_path.c_str(), "w");
    if (file == NULL)
    {
        printLog_E("%s gpio%d failed: cannot open %s", action, gpio_id_, control_path.c_str());
        exit(1);
    }
    fprintf(file, "%d", gpio_id_);
    fclose(file);
    printLog_I("%s gpio%d success", action, gpio_id_);
    usleep(kSysfsSettleUs);
}

void GpioRaspberryPi::track_io_state(bool ok, bool& failed, const char* action)
{
    if (!ok && !failed)
    {
        printLog_E("%s gpio%d value through %s failed", action, gpio_id_, value_path_.c_str());
    }
    else if (ok && failed)
    {
        printLog_I("%s gpio%d value recovered", action, gpio_id_);
    }
    failed = !ok;
}

bool GpioRaspberryPi::set_direction(GpioDirection direction)
{
    direction_ = direction;
    std::string direction_path = std::string(kGpioSysfsRoot) + "gpio" + std::to_string(gpio_id_) + "/direction";
    printLog_D("Set direction through %s", direction_path.c_str());

    FILE* file = fopen(direction_path.c_str(), "w");
    if (file == NULL)
    {
        printLog_E("Port gpio%d has not been exported", gpio_id_);
        return false;
    }

    bool is_input = (direction_ == GpioDirection::INPUT);
    fprintf(file, "%s", is_input ? "in" : "out");
    printLog_I("GPIO%d direction is %s", gpio_id_, is_input ? "INPUT" : "OUTPUT");
    fclose(file);
    return true;
}

bool GpioRaspberryPi::set_value(GpioValue value)
{
    if (direction_ == GpioDirection::INPUT)
    {
        printLog_E("GPIO%d cannot set a value because its direction is INPUT", gpio_id_);
        exit(1);
    }

    FILE* file = fopen(value_path_.c_str(), "w");
    track_io_state(file != NULL, write_failed_, "Write");
    if (file == NULL)
    {
        return false;
    }
    bool is_high = (value == GpioValue::HIGH);
    fprintf(file, "%d", is_high ? 1 : 0);
    fclose(file);
    return true;
}

bool GpioRaspberryPi::read_value_file(int& number)
{
    FILE* file = fopen(value_path_.c_str(), "r");
    if (file == NULL)
    {
        return false;
    }
    bool read_ok = (fscanf(file, "%d", &number) == 1);
    fclose(file);
    return read_ok;
}

GpioValue GpioRaspberryPi::get_value()
{
    if (direction_ == GpioDirection::OUTPUT)
    {
        printLog_E("GPIO%d cannot get a value because its direction is OUTPUT", gpio_id_);
        exit(1);
    }

    int number = 0;
    bool read_ok = read_value_file(number);
    track_io_state(read_ok, read_failed_, "Read");
    if (read_ok)
    {
        last_value_ = (number == 0) ? GpioValue::LOW : GpioValue::HIGH;
    }
    return last_value_;
}

}
