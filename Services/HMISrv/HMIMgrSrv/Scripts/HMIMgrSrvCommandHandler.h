#ifndef HMI_SRV_COMMAND_HANDLE
#define HMI_SRV_COMMAND_HANDLE
#include "ServiceCommandHandler.h"

class HMIMgrSrvCommandHandler : public ServiceCommandHandler
{
public:
    // Register the HMIMgrSrv aliases: setLedPattern
    HMIMgrSrvCommandHandler();
};

#endif
