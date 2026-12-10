#ifndef SERVICE_ADAPTER_H
#define SERVICE_ADAPTER_H

#include <ServiceInterface/ServiceInterface.h>
#include <ServiceReceiver/BnServiceReceiver.h>

#include "BinderAdapter.h"

namespace emergency_call
{
typedef BinderAdapter<ServiceInterface::IServiceInterface, ServiceReceiver::BnServiceReceiver> ServiceAdapter;

enum AdapterId : int32_t
{
    ADAPTER_HMI = 1,
    ADAPTER_AUDIO = 2,
    ADAPTER_MQTT = 3,
    ADAPTER_OTA = 4
};
}

#endif
