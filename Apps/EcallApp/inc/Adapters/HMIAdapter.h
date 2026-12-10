#ifndef HMI_ADAPTER_H
#define HMI_ADAPTER_H
#include <string>

#include "ServiceAdapter.h"

namespace emergency_call
{
class HMIAdapter : public ServiceAdapter
{
public:
    // Return the process wide HMI adapter
    static HMIAdapter& get_instance();
    // Send HMI_SET_LED_PATTERN (one-way)
    int32_t request_led_pattern(const std::string& pattern);

private:
    // Bind the adapter to its service name
    HMIAdapter();
};
}
#endif
