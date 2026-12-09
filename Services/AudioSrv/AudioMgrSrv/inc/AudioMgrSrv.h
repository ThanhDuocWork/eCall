#ifndef _AUDIO_MGR_SRV_H_
#define _AUDIO_MGR_SRV_H_

#include <cstdint>
#include <memory>
#include <string>

#include "ServiceBase.h"

class AudioMgrSrv : public svc::ServiceBase
{
public:
    // Create the audio service with a simulated playback
    AudioMgrSrv();

    // Stop the worker
    ~AudioMgrSrv();

protected:
    // Return true for AUDIO_PLAY and AUDIO_STOP
    bool supports_command(int32_t id) const override;

    // Require a non-empty "file" string for AUDIO_PLAY
    int32_t validate_command(int32_t id, const utils::JsonPayload& payload) override;

    // Start or stop the simulated playback on the worker
    void handle_command(const svc::CommandEvent& command) override;

    // Finish the simulated playback when its delayed event fires
    void handle_internal_event(const utils::EventData& event) override;

private:
    enum InternalEvent : int32_t
    {
        EV_PLAYBACK_DONE = 911
    };

    // Start playing the file of an AUDIO_PLAY command
    void start_playback(const svc::CommandEvent& command);

    // Stop the current playback for an AUDIO_STOP command
    void stop_playback();

    // End the current playback, answer AUDIO_PLAY with state and notify AUDIO_STATE STOPPED
    void end_playback(const char* state);

    // Notify AUDIO_STATE to every receiver
    void notify_state(const char* state, const std::string& file);

    std::shared_ptr<svc::CommandEvent> play_command_;
    std::string file_;
    int32_t play_token_;
};

#endif
