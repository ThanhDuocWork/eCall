#ifndef OTA_SRV_COMMAND_HANDLE
#define OTA_SRV_COMMAND_HANDLE
#include "ServiceCommandHandler.h"

class OtaMgrSrvCommandHandler : public ServiceCommandHandler
{
public:
    // Register the OtaMgrSrv aliases: otaTrigger, getStatus, otaConfirm, otaAbort
    OtaMgrSrvCommandHandler();
};

#endif
