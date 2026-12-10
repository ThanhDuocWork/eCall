#ifndef AUDIO_ADAPTER_H
#define AUDIO_ADAPTER_H
#include <string>

#include "ServiceAdapter.h"

namespace emergency_call
{
class AudioAdapter : public ServiceAdapter
{
public:
    // Return the process wide Audio adapter
    static AudioAdapter& get_instance();
    // Send AUDIO_PLAY, returns the seq of its response (sent when playback finishes)
    int32_t play_audio(const std::string& file_path);
    // Send AUDIO_STOP (one-way)
    int32_t stop_audio();

private:
    // Bind the adapter to its service name
    AudioAdapter();
};
}
#endif
