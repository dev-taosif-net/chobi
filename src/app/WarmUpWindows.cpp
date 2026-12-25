// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/WarmUp.h"

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <system_error>
#include <thread>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include "app/Bench.h"

namespace chobi {

struct AudioWarmUp::State {
  std::mutex mutex;
  std::condition_variable changed;
  bool released = false;
};

namespace {

using Microsoft::WRL::ComPtr;

// Long enough for a slow drive to deliver the video, short enough not to keep the card awake.
constexpr std::chrono::seconds kLongestHold{10};

// Connects to the speakers the way mpv will (default device, shared), without starting playback.
ComPtr<IAudioClient> openSpeakers() {
  ComPtr<IMMDeviceEnumerator> devices;
  ComPtr<IMMDevice> speakers;
  ComPtr<IAudioClient> client;
  if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                              IID_PPV_ARGS(&devices))) ||
      FAILED(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, &speakers)) ||
      FAILED(speakers->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(client.GetAddressOf())))) {
    return nullptr;
  }
  WAVEFORMATEX* format = nullptr;
  if (FAILED(client->GetMixFormat(&format))) return nullptr;
  const HRESULT opened =
      client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 0, 0, format, nullptr);
  CoTaskMemFree(format);
  return SUCCEEDED(opened) ? client : nullptr;
}

}  // namespace

void AudioWarmUp::start() {
  if (state_) return;
  state_ = std::make_shared<State>();
  try {
    // Detached: Windows' audio service can hang, and closing Chobi must not wait for it.
    std::thread([state = state_] {
      if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return;
      {
        const ComPtr<IAudioClient> speakers = openSpeakers();
        if (speakers) {
          bench::mark("audio-awake");
          std::unique_lock lock(state->mutex);
          state->changed.wait_for(lock, kLongestHold, [&] { return state->released; });
        }
      }
      CoUninitialize();
    }).detach();
  } catch (const std::system_error&) {
    // No thread to be had: the video only starts a little later.
  }
}

void AudioWarmUp::release() {
  if (!state_) return;
  {
    const std::lock_guard lock(state_->mutex);
    state_->released = true;
  }
  state_->changed.notify_all();
}

}  // namespace chobi
