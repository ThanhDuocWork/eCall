#include "AudioMgrSrvCommandHandler.h"

#include <climits>
#include <cstdlib>

#include "JsonPayload.h"
#include "ServiceDef.h"

AudioMgrSrvCommandHandler::AudioMgrSrvCommandHandler() : ServiceCommandHandler(svc::name::kAudio)
{
    add_alias("playAudio", svc::cmd::kAudioPlay, "playAudio <file>", "Play the Audio file from input",
              [](const std::vector<std::string>& args, std::string& payload) -> bool
              {
                  if (args.size() != 1)
                  {
                      return false;
                  }
                  char resolved[PATH_MAX];
                  std::string file = args[0];
                  if (realpath(file.c_str(), resolved) != nullptr)
                  {
                      file = resolved;
                  }
                  utils::JsonPayload json;
                  json.set("file", file);
                  payload = json.to_string();
                  return true;
              });
    add_alias("stopAudio", svc::cmd::kAudioStop, "stopAudio", "Stop the audio being played",
              [](const std::vector<std::string>& args, std::string& payload) -> bool
              {
                  payload = "{}";
                  return args.empty();
              });
}
