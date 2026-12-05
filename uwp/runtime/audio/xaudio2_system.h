#pragma once
#include <rex/audio/audio_system.h>
namespace rex::audio::uwp {
std::unique_ptr<AudioSystem> CreateAudioSystem(runtime::FunctionDispatcher* dispatcher);
}
