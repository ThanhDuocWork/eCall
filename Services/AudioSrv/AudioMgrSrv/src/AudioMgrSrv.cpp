#include "AudioMgrSrv.h"

#include <unistd.h>

namespace
{
const char* const kLogTag = "AudioMgrSrv";
}

namespace
{
const uint32_t kFakePlaybackMs = 2000;
}

AudioMgrSrv::AudioMgrSrv() : ServiceBase(svc::name::kAudio), play_token_(0)
{
}

AudioMgrSrv::~AudioMgrSrv()
{
    stop();
}

bool AudioMgrSrv::supports_command(int32_t id) const
{
    return id == svc::cmd::kAudioPlay || id == svc::cmd::kAudioStop;
}

int32_t AudioMgrSrv::validate_command(int32_t id, const utils::JsonPayload& payload)
{
    if (id == svc::cmd::kAudioPlay)
    {
        std::string file;
        if (!payload.get_string("file", file) || file.empty())
        {
            return svc::result::kBadPayload;
        }
    }
    return svc::result::kOk;
}

void AudioMgrSrv::handle_command(const svc::CommandEvent& command)
{
    if (command.get_message_id() == svc::cmd::kAudioPlay)
    {
        start_playback(command);
        return;
    }
    stop_playback();
}

void AudioMgrSrv::start_playback(const svc::CommandEvent& command)
{
    if (play_command_ != nullptr)
    {
        respond(command, svc::result::kBusy, "");
        return;
    }
    utils::JsonPayload json;
    std::string file;
    if (!json.parse(command.payload) || !json.get_string("file", file))
    {
        respond(command, svc::result::kBadPayload, "");
        return;
    }
    if (access(file.c_str(), R_OK) != 0)
    {
        printLog_E("Cannot read audio file %s", file.c_str());
        utils::JsonPayload error;
        error.set("file", file);
        respond(command, svc::result::kIoError, error.to_string());
        return;
    }
    play_command_ = std::make_shared<svc::CommandEvent>(command);
    file_ = file;
    ++play_token_;
    printLog_I("Play audio %s (simulated %u ms)", file.c_str(), kFakePlaybackMs);
    notify_state("PLAYING", file_);
    post_internal(EV_PLAYBACK_DONE, play_token_, "", kFakePlaybackMs);
}

void AudioMgrSrv::stop_playback()
{
    if (play_command_ == nullptr)
    {
        printLog_I("AUDIO_STOP while nothing is playing");
        return;
    }
    cancel(EV_PLAYBACK_DONE);
    printLog_I("Stop audio %s", file_.c_str());
    end_playback("STOPPED");
}

void AudioMgrSrv::handle_internal_event(const utils::EventData& event)
{
    if (event.get_message_id() != EV_PLAYBACK_DONE)
    {
        ServiceBase::handle_internal_event(event);
        return;
    }
    if (play_command_ == nullptr || event.seq != play_token_)
    {
        return;
    }
    printLog_I("Play audio %s finished", file_.c_str());
    end_playback("FINISHED");
}

void AudioMgrSrv::end_playback(const char* state)
{
    std::shared_ptr<svc::CommandEvent> command = play_command_;
    const std::string file = file_;
    play_command_.reset();
    file_.clear();
    utils::JsonPayload json;
    json.set("state", state);
    json.set("file", file);
    respond(*command, svc::result::kOk, json.to_string());
    notify_state("STOPPED", file);
}

void AudioMgrSrv::notify_state(const char* state, const std::string& file)
{
    utils::JsonPayload json;
    json.set("state", state);
    json.set("file", file);
    notify_all(svc::cmd::kAudioState, json.to_string());
}
