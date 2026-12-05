// UWP XAudio2 output for the existing ReXGlue audio worker and XMA decoder.
#include "xaudio2_system.h"
#include <rex/audio/audio_driver.h>
#include <rex/audio/conversion.h>
#include <rex/audio/flags.h>
#include <rex/thread.h>
#include <xaudio2.h>
#include <wrl/client.h>
#include <array>
#include <atomic>
#include <condition_variable>
#include <future>
#include <mutex>
#include <thread>

REXCVAR_DEFINE_BOOL(audio_mute, false, "Audio", "Mute audio output");

namespace rex::audio::uwp {
class Driver final : public AudioDriver, public IXAudio2VoiceCallback, public IXAudio2EngineCallback {
 public:
  Driver(memory::Memory* memory, rex::thread::Semaphore* semaphore)
      : AudioDriver(memory), semaphore_(semaphore) {}
  ~Driver() override { Shutdown(); }
  bool Initialize() {
    std::promise<bool> initialized;
    auto result = initialized.get_future();
    management_ = std::thread([this, ready = std::move(initialized)]() mutable {
      const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
      bool ok = false;
      if (SUCCEEDED(com)) {
        ok = SUCCEEDED(XAudio2Create(engine_.GetAddressOf(), 0, XAUDIO2_DEFAULT_PROCESSOR));
        if (ok) ok = SUCCEEDED(engine_->RegisterForCallbacks(this));
        if (ok) ok = SUCCEEDED(engine_->CreateMasteringVoice(&master_));
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
        format.nChannels = 2;
        format.nSamplesPerSec = 48000;
        format.wBitsPerSample = 32;
        format.nBlockAlign = 8;
        format.nAvgBytesPerSec = 384000;
        if (ok) ok = SUCCEEDED(engine_->CreateSourceVoice(&voice_, &format, 0, 2.0f, this));
        if (ok) ok = SUCCEEDED(voice_->Start());
      }
      ready.set_value(ok);
      if (ok) {
        std::unique_lock lock(lifecycle_mutex_);
        shutdown_.wait(lock, [this] { return stopping_.load(); });
      }
      // Caller has stopped submitting before signalling shutdown. DestroyVoice
      // waits for outstanding callbacks before the frame storage is destroyed.
      if (engine_) engine_->UnregisterForCallbacks(this);
      if (voice_) { voice_->DestroyVoice(); voice_ = nullptr; }
      if (master_) { master_->DestroyVoice(); master_ = nullptr; }
      engine_.Reset();
      if (SUCCEEDED(com)) CoUninitialize();
    });
    const bool ok = result.get();
    if (!ok) { management_.join(); failed_.store(true); }
    return ok;
  }
  void SubmitFrame(uint32_t pointer) override {
    std::lock_guard lock(submit_mutex_);
    if (stopping_.load()) return;
    if (failed_.load()) { semaphore_->Release(1, nullptr); return; }
    Frame* frame = nullptr;
    for (auto& candidate : frames_) {
      if (!candidate.busy.exchange(true)) { frame = &candidate; break; }
    }
    if (!frame) { failed_.store(true); semaphore_->Release(1, nullptr); return; }
    const float gain = REXCVAR_GET(audio_mute) ? 0.0f : GetOutputGain();
    conversion::sequential_6_BE_to_interleaved_2_LE(
        frame->samples.data(), memory_->TranslateVirtual<float*>(pointer), 256, GetStereoFold(), gain);
    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes = static_cast<UINT32>(sizeof(frame->samples));
    buffer.pAudioData = reinterpret_cast<BYTE const*>(frame->samples.data());
    buffer.PlayLength = 256;
    buffer.pContext = frame;
    if (FAILED(voice_->SubmitSourceBuffer(&buffer)) || failed_.load()) {
      failed_.store(true);
      Complete(frame);
    }
  }
  void Shutdown() {
    {
      std::lock_guard submit(submit_mutex_);
      std::lock_guard lifecycle(lifecycle_mutex_);
      stopping_.store(true);
    }
    shutdown_.notify_all();
    if (management_.joinable()) management_.join();
  }
  void STDMETHODCALLTYPE OnBufferEnd(void* context) noexcept override { Complete(static_cast<Frame*>(context)); }
  void STDMETHODCALLTYPE OnVoiceError(void* context, HRESULT) noexcept override {
    failed_.store(true);
    Complete(static_cast<Frame*>(context));
  }
  void STDMETHODCALLTYPE OnCriticalError(HRESULT) noexcept override {
    failed_.store(true);
    // Recover worker tokens even if a disconnected endpoint never returns
    // OnBufferEnd. New submissions observe failed_ and release their token.
    for (auto& frame : frames_) Complete(&frame);
  }
  void STDMETHODCALLTYPE OnProcessingPassStart() noexcept override {}
  void STDMETHODCALLTYPE OnProcessingPassEnd() noexcept override {}
  void STDMETHODCALLTYPE OnStreamEnd() noexcept override {}
  void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() noexcept override {}
  void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) noexcept override {}
  void STDMETHODCALLTYPE OnBufferStart(void*) noexcept override {}
  void STDMETHODCALLTYPE OnLoopEnd(void*) noexcept override {}
 private:
  struct Frame { std::array<float, 512> samples{}; std::atomic<bool> busy{false}; };
  void Complete(Frame* frame) {
    if (frame && frame->busy.exchange(false) && !stopping_.load()) semaphore_->Release(1, nullptr);
  }
  std::array<Frame, 64> frames_{}; // Matches AudioSystem::kMaximumQueuedFrames.
  rex::thread::Semaphore* semaphore_;
  Microsoft::WRL::ComPtr<IXAudio2> engine_;
  IXAudio2MasteringVoice* master_ = nullptr;
  IXAudio2SourceVoice* voice_ = nullptr;
  std::mutex submit_mutex_, lifecycle_mutex_;
  std::condition_variable shutdown_;
  std::thread management_;
  std::atomic<bool> stopping_{false}, failed_{false};
};
class System final : public AudioSystem {
 public:
  explicit System(runtime::FunctionDispatcher* dispatcher) : AudioSystem(dispatcher) {}
  X_STATUS CreateDriver(size_t, rex::thread::Semaphore* semaphore, AudioDriver** result) override {
    *result = nullptr;
    auto driver = std::make_unique<Driver>(memory_, semaphore);
    if (!driver->Initialize()) return X_STATUS_UNSUCCESSFUL;
    *result = driver.release();
    return X_STATUS_SUCCESS;
  }
  void DestroyDriver(AudioDriver* driver) override { delete driver; }
};
std::unique_ptr<AudioSystem> CreateAudioSystem(runtime::FunctionDispatcher* dispatcher) {
  return std::make_unique<System>(dispatcher);
}
}  // namespace rex::audio::uwp
