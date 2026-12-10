#include "AudioAdapter.h"

#include <climits>
#include <cstdlib>

#include "JsonPayload.h"

namespace emergency_call
{
namespace
{
constexpr const char* kFileField = "file";
constexpr const char* kEmptyPayload = "{}";
}

AudioAdapter::AudioAdapter() : ServiceAdapter(svc::name::kAudio, ADAPTER_AUDIO)
{
}

AudioAdapter& AudioAdapter::get_instance()
{
    static AudioAdapter instance;
    return instance;
}

int32_t AudioAdapter::play_audio(const std::string& file_path)
{
    std::string file = file_path;
    char resolved[PATH_MAX];
    if (realpath(file_path.c_str(), resolved) != nullptr)
    {
        file = resolved;
    }
    utils::JsonPayload json;
    json.set(kFileField, file);
    return request(svc::cmd::kAudioPlay, json.to_string());
}

int32_t AudioAdapter::stop_audio()
{
    return send_one_way(svc::cmd::kAudioStop, kEmptyPayload);
}
}
