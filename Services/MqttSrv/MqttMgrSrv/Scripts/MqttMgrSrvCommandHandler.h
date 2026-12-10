#ifndef MQTT_SRV_COMMAND_HANDLE
#define MQTT_SRV_COMMAND_HANDLE
#include "ServiceCommandHandler.h"

class MqttMgrSrvCommandHandler : public ServiceCommandHandler
{
public:
    // Register the MqttMgrSrv aliases: publishMsd, connect, subscribe, disconnect, inject
    MqttMgrSrvCommandHandler();
};

#endif
