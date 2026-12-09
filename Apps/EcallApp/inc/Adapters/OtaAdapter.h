#ifndef OTA_ADAPTER_H
#define OTA_ADAPTER_H
#include <string>

#include "ServiceAdapter.h"

namespace emergency_call
{
class OtaAdapter : public ServiceAdapter
{
public:
    // Return the process wide OTA adapter
    static OtaAdapter& get_instance();
    // Send OTA_TRIGGER, returns the seq of its response
    int32_t trigger(const std::string& version, const std::string& url);
    // Send OTA_GET_STATUS, returns the seq of its response
    int32_t get_status();
    // Send OTA_CONFIRM for the trial version, returns the seq of its response
    int32_t confirm(const std::string& version);
    // Send OTA_ABORT (one-way)
    int32_t abort();

private:
    // Bind the adapter to its service name
    OtaAdapter();
};
}

#endif
