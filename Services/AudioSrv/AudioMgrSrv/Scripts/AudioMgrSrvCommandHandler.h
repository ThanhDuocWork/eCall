#ifndef AUDIO_SRV_COMMAND_HANDLE
#define AUDIO_SRV_COMMAND_HANDLE
#include "ServiceCommandHandler.h"

class AudioMgrSrvCommandHandler : public ServiceCommandHandler
{
public:
    // Register the AudioMgrSrv aliases: playAudio, stopAudio
    AudioMgrSrvCommandHandler();
};

#endif
