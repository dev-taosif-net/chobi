// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/SystemMediaWindows.h"

#include <algorithm>
#include <cmath>
#include <system_error>
#include <utility>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <eventtoken.h>
#include <inspectable.h>
#include <roapi.h>
#include <winstring.h>

namespace chobi {

// The parts of Windows.Media used here. MinGW-w64's windows.media.h can't be included in C++ (13.0
// defines a type twice) and lacks IVideoDisplayProperties. The IDs and the order of the methods are
// those in Windows.Media.winmd, which every Windows has in System32/WinMetadata; the order is what
// counts, so methods that aren't needed are there only to keep their place.
//
// Not in an unnamed namespace: GCC would conclude that nobody implements them and replace the calls
// by calls to nowhere.
namespace winrt {

struct TimeSpan {
  INT64 ticks;  // of 100 ns
};
constexpr double kTicksPerSecond = 1e7;

enum class PlaybackStatus : INT32 { Closed, Changing, Stopped, Playing, Paused };
enum class PlaybackType : INT32 { Unknown, Music, Video, Image };
enum class Button : INT32 {
  Play,
  Pause,
  Stop,
  Record,
  FastForward,
  Rewind,
  Next,
  Previous,
  ChannelUp,
  ChannelDown
};

#define CHOBI_METHOD(name, ...) virtual HRESULT STDMETHODCALLTYPE name(__VA_ARGS__) = 0;
#define CHOBI_UNUSED(name) virtual void STDMETHODCALLTYPE name() = 0;

struct IControlsInterop : public IInspectable {
  static constexpr GUID kId = {
      0xddb0472d, 0xc911, 0x4a1f, {0x86, 0xd9, 0xdc, 0x3d, 0x71, 0xa9, 0x5f, 0x5a}};
  CHOBI_METHOD(GetForWindow, HWND window, REFIID id, void** controls)
};

struct IVideoProperties : public IInspectable {
  CHOBI_UNUSED(get_Title)
  CHOBI_METHOD(put_Title, HSTRING value)
  CHOBI_UNUSED(get_Subtitle)
  CHOBI_UNUSED(put_Subtitle)
};

struct IDisplayUpdater : public IInspectable {
  CHOBI_UNUSED(get_Type)
  CHOBI_METHOD(put_Type, PlaybackType value)
  CHOBI_UNUSED(get_AppMediaId)
  CHOBI_UNUSED(put_AppMediaId)
  CHOBI_UNUSED(get_Thumbnail)
  CHOBI_UNUSED(put_Thumbnail)
  CHOBI_UNUSED(get_MusicProperties)
  CHOBI_METHOD(get_VideoProperties, IVideoProperties** value)
  CHOBI_UNUSED(get_ImageProperties)
  CHOBI_UNUSED(CopyFromFileAsync)
  CHOBI_METHOD(ClearAll, void)
  CHOBI_METHOD(Update, void)
};

struct ITimeline : public IInspectable {
  static constexpr GUID kId = {
      0x5125316a, 0xc3a2, 0x475b, {0x85, 0x07, 0x93, 0x53, 0x4d, 0xc8, 0x8f, 0x15}};
  CHOBI_UNUSED(get_StartTime)
  CHOBI_METHOD(put_StartTime, TimeSpan value)
  CHOBI_UNUSED(get_EndTime)
  CHOBI_METHOD(put_EndTime, TimeSpan value)
  CHOBI_UNUSED(get_MinSeekTime)
  CHOBI_METHOD(put_MinSeekTime, TimeSpan value)
  CHOBI_UNUSED(get_MaxSeekTime)
  CHOBI_METHOD(put_MaxSeekTime, TimeSpan value)
  CHOBI_UNUSED(get_Position)
  CHOBI_METHOD(put_Position, TimeSpan value)
};

struct IControls : public IInspectable {
  static constexpr GUID kId = {
      0x99fa3ff4, 0x1742, 0x42a6, {0x90, 0x2e, 0x08, 0x7d, 0x41, 0xf9, 0x65, 0xec}};
  CHOBI_UNUSED(get_PlaybackStatus)
  CHOBI_METHOD(put_PlaybackStatus, PlaybackStatus value)
  CHOBI_METHOD(get_DisplayUpdater, IDisplayUpdater** value)
  CHOBI_UNUSED(get_SoundLevel)
  CHOBI_UNUSED(get_IsEnabled)
  CHOBI_METHOD(put_IsEnabled, boolean value)
  CHOBI_UNUSED(get_IsPlayEnabled)
  CHOBI_METHOD(put_IsPlayEnabled, boolean value)
  CHOBI_UNUSED(get_IsStopEnabled)
  CHOBI_METHOD(put_IsStopEnabled, boolean value)
  CHOBI_UNUSED(get_IsPauseEnabled)
  CHOBI_METHOD(put_IsPauseEnabled, boolean value)
  CHOBI_UNUSED(get_IsRecordEnabled)
  CHOBI_UNUSED(put_IsRecordEnabled)
  CHOBI_UNUSED(get_IsFastForwardEnabled)
  CHOBI_UNUSED(put_IsFastForwardEnabled)
  CHOBI_UNUSED(get_IsRewindEnabled)
  CHOBI_UNUSED(put_IsRewindEnabled)
  CHOBI_UNUSED(get_IsPreviousEnabled)
  CHOBI_METHOD(put_IsPreviousEnabled, boolean value)
  CHOBI_UNUSED(get_IsNextEnabled)
  CHOBI_METHOD(put_IsNextEnabled, boolean value)
  CHOBI_UNUSED(get_IsChannelUpEnabled)
  CHOBI_UNUSED(put_IsChannelUpEnabled)
  CHOBI_UNUSED(get_IsChannelDownEnabled)
  CHOBI_UNUSED(put_IsChannelDownEnabled)
  CHOBI_METHOD(add_ButtonPressed, IUnknown* handler, EventRegistrationToken* token)
  CHOBI_METHOD(remove_ButtonPressed, EventRegistrationToken token)
  CHOBI_UNUSED(add_PropertyChanged)
  CHOBI_UNUSED(remove_PropertyChanged)
};

struct IControls2 : public IInspectable {
  static constexpr GUID kId = {
      0xea98d2f6, 0x7f3c, 0x4af2, {0xa5, 0x86, 0x72, 0x88, 0x98, 0x08, 0xef, 0xb1}};
  CHOBI_UNUSED(get_AutoRepeatMode)
  CHOBI_UNUSED(put_AutoRepeatMode)
  CHOBI_UNUSED(get_ShuffleEnabled)
  CHOBI_UNUSED(put_ShuffleEnabled)
  CHOBI_UNUSED(get_PlaybackRate)
  CHOBI_METHOD(put_PlaybackRate, double value)
  CHOBI_METHOD(UpdateTimelineProperties, ITimeline* value)
  CHOBI_METHOD(add_PlaybackPositionChangeRequested, IUnknown* handler,
               EventRegistrationToken* token)
  CHOBI_METHOD(remove_PlaybackPositionChangeRequested, EventRegistrationToken token)
  // The rest isn't used.
};

// What the handlers are given. kHandlerId is that of TypedEventHandler<controls, these arguments>,
// calculated from their IDs the way the WinRT type system prescribes.
struct IButtonArgs : public IInspectable {
  static constexpr GUID kHandlerId = {
      0x0557e996, 0x7b23, 0x5bae, {0xaa, 0x81, 0xea, 0x0d, 0x67, 0x11, 0x43, 0xa4}};
  CHOBI_METHOD(get_Button, Button* value)
};

struct ISeekArgs : public IInspectable {
  static constexpr GUID kHandlerId = {
      0x44e34f15, 0xbdc0, 0x50a7, {0xac, 0xe4, 0x39, 0xe9, 0x1f, 0xb7, 0x53, 0xf1}};
  CHOBI_METHOD(get_RequestedPlaybackPosition, TimeSpan* value)
};

template <typename Args>
struct IHandler : public IUnknown {
  CHOBI_METHOD(Invoke, IInspectable* sender, Args* args)
};

#undef CHOBI_METHOD
#undef CHOBI_UNUSED

}  // namespace winrt

namespace {

using namespace winrt;
using Event = SystemMedia::Event;

constexpr wchar_t kControlsClass[] = L"Windows.Media.SystemMediaTransportControls";
constexpr wchar_t kTimelineClass[] =
    L"Windows.Media.SystemMediaTransportControlsTimelineProperties";
constexpr wchar_t kWindowClass[] = L"ChobiMediaControls";

// An owned interface pointer.
template <typename T>
class Com {
 public:
  Com() = default;
  ~Com() { reset(); }
  Com(const Com&) = delete;
  Com& operator=(const Com&) = delete;

  void reset() {
    if (T* p = std::exchange(p_, nullptr)) p->Release();
  }
  T* operator->() const { return p_; }
  T* get() const { return p_; }
  explicit operator bool() const { return p_ != nullptr; }
  T** out() {
    reset();
    return &p_;
  }
  void** outVoid() { return reinterpret_cast<void**>(out()); }

 private:
  T* p_ = nullptr;
};

// The WinRT functions, looked up so that chobi.exe starts without them too.
struct Runtime {
  decltype(&::RoInitialize) initialize = nullptr;
  decltype(&::RoUninitialize) uninitialize = nullptr;
  decltype(&::RoGetActivationFactory) factory = nullptr;
  decltype(&::RoActivateInstance) activate = nullptr;
  decltype(&::WindowsCreateString) createString = nullptr;
  decltype(&::WindowsDeleteString) deleteString = nullptr;

  bool load() {
    const HMODULE dll = LoadLibraryExW(L"combase.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dll) return false;
    const auto find = [dll](auto& function, const char* name) {
      function = reinterpret_cast<std::decay_t<decltype(function)>>(
          reinterpret_cast<void*>(GetProcAddress(dll, name)));
      return function != nullptr;
    };
    return find(initialize, "RoInitialize") && find(uninitialize, "RoUninitialize") &&
           find(factory, "RoGetActivationFactory") && find(activate, "RoActivateInstance") &&
           find(createString, "WindowsCreateString") && find(deleteString, "WindowsDeleteString");
  }
};

class String {
 public:
  String(const Runtime& runtime, const std::wstring& text) : runtime_(runtime) {
    if (FAILED(runtime.createString(text.c_str(), static_cast<UINT32>(text.size()), &string_))) {
      string_ = nullptr;  // which is the empty string
    }
  }
  ~String() { runtime_.deleteString(string_); }
  String(const String&) = delete;
  String& operator=(const String&) = delete;
  HSTRING get() const { return string_; }

 private:
  const Runtime& runtime_;
  HSTRING string_ = nullptr;
};

// Called by Windows on threads of its own, for as long as it holds on to it.
template <typename Args>
class Handler final : public IHandler<Args> {
 public:
  using Translate = bool (*)(Args*, Event*);

  Handler(std::shared_ptr<SystemMedia::Listener> listener, Translate translate)
      : listener_(std::move(listener)), translate_(translate) {}
  virtual ~Handler() = default;

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** object) override {
    if (!object) return E_POINTER;
    // Agile: may be called on any thread directly.
    if (IsEqualIID(id, __uuidof(IUnknown)) || IsEqualIID(id, __uuidof(IAgileObject)) ||
        IsEqualIID(id, Args::kHandlerId)) {
      *object = static_cast<IHandler<Args>*>(this);
      AddRef();
      return S_OK;
    }
    *object = nullptr;
    return E_NOINTERFACE;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
  ULONG STDMETHODCALLTYPE Release() override {
    const ULONG left = --references_;
    if (left == 0) delete this;
    return left;
  }
  HRESULT STDMETHODCALLTYPE Invoke(IInspectable*, Args* args) override {
    Event event{};
    if (args && translate_(args, &event)) listener_->send(event);
    return S_OK;
  }

 private:
  std::atomic<ULONG> references_{1};
  std::shared_ptr<SystemMedia::Listener> listener_;
  Translate translate_;
};

bool fromButton(IButtonArgs* args, Event* event) {
  Button button{};
  if (FAILED(args->get_Button(&button))) return false;
  switch (button) {
    case Button::Play: event->kind = Event::Kind::Play; break;
    case Button::Pause: event->kind = Event::Kind::Pause; break;
    case Button::Stop: event->kind = Event::Kind::Stop; break;
    case Button::Next: event->kind = Event::Kind::Next; break;
    case Button::Previous: event->kind = Event::Kind::Previous; break;
    default: return false;
  }
  return true;
}

bool fromSeek(ISeekArgs* args, Event* event) {
  TimeSpan time{};
  if (FAILED(args->get_RequestedPlaybackPosition(&time))) return false;
  *event = {Event::Kind::Seek, static_cast<double>(time.ticks) / kTicksPerSecond};
  return true;
}

TimeSpan toTime(double seconds) {
  // Broken files report absurd times; converting those would be undefined.
  constexpr double kMax = 1e11;
  if (!std::isfinite(seconds)) return {0};
  return {std::llround(std::clamp(seconds, 0.0, kMax) * kTicksPerSecond)};
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
  if (message == WM_CLOSE) return 0;  // meant for the visible window; the thread closes this one
  return DefWindowProcW(window, message, wParam, lParam);
}

// The connection to Windows. Lives and is used on one thread.
class Session {
 public:
  Session(const Runtime& runtime, const std::shared_ptr<SystemMedia::Listener>& listener)
      : runtime_(runtime) {
    // A window of our own instead of the player's: that one belongs to the GUI thread, and Qt may
    // replace it. Not a message-only one, which Windows doesn't accept here.
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW type{};
    type.lpfnWndProc = windowProc;
    type.hInstance = instance;
    type.lpszClassName = kWindowClass;
    RegisterClassW(&type);
    window_ = CreateWindowExW(0, kWindowClass, L"Chobi", 0, 0, 0, 0, 0, nullptr, nullptr, instance,
                              nullptr);
    if (!window_) return;

    Com<IControlsInterop> interop;
    const String name(runtime, kControlsClass);
    if (FAILED(runtime.factory(name.get(), IControlsInterop::kId, interop.outVoid())) ||
        FAILED(interop->GetForWindow(window_, IControls::kId, controls_.outVoid()))) {
      controls_.reset();
      return;
    }
    controls_->put_IsEnabled(FALSE);  // until there is something to show

    auto* buttons = new Handler<IButtonArgs>(listener, fromButton);
    controls_->add_ButtonPressed(buttons, &buttonToken_);
    buttons->Release();
    if (SUCCEEDED(controls_->QueryInterface(IControls2::kId, controls2_.outVoid()))) {
      auto* seeks = new Handler<ISeekArgs>(listener, fromSeek);
      controls2_->add_PlaybackPositionChangeRequested(seeks, &seekToken_);
      seeks->Release();
    } else {
      controls2_.reset();
    }
  }

  ~Session() {
    if (controls2_) controls2_->remove_PlaybackPositionChangeRequested(seekToken_);
    if (controls_) {
      controls_->remove_ButtonPressed(buttonToken_);
      controls_->put_IsEnabled(FALSE);
    }
    controls2_.reset();
    controls_.reset();
    if (window_) DestroyWindow(window_);
    UnregisterClassW(kWindowClass, GetModuleHandleW(nullptr));
  }

  bool isValid() const { return static_cast<bool>(controls_); }

  // Returns whether the media keys come here now.
  bool apply(const SystemMedia::State& state) {
    if (!state.enabled) {
      controls_->put_IsEnabled(FALSE);
      enabled_ = false;
      return false;
    }
    controls_->put_IsPlayEnabled(state.open);
    controls_->put_IsPauseEnabled(state.open);
    controls_->put_IsStopEnabled(state.open);
    controls_->put_IsNextEnabled(state.canSkip);
    controls_->put_IsPreviousEnabled(state.canSkip);
    if (!enabled_ || state.title != title_) showTitle(state.title);
    controls_->put_PlaybackStatus(!state.open     ? PlaybackStatus::Stopped
                                  : state.playing ? PlaybackStatus::Playing
                                                  : PlaybackStatus::Paused);
    showTimeline(state);
    if (!enabled_) enabled_ = SUCCEEDED(controls_->put_IsEnabled(TRUE));
    return enabled_;
  }

 private:
  void showTitle(const std::wstring& title) {
    title_ = title;
    Com<IDisplayUpdater> display;
    if (FAILED(controls_->get_DisplayUpdater(display.out()))) return;
    display->ClearAll();
    display->put_Type(PlaybackType::Video);
    Com<IVideoProperties> video;
    if (SUCCEEDED(display->get_VideoProperties(video.out()))) {
      video->put_Title(String(runtime_, title).get());
    }
    display->Update();
  }

  void showTimeline(const SystemMedia::State& state) {
    if (!controls2_) return;
    controls2_->put_PlaybackRate(state.rate);
    Com<IInspectable> object;
    Com<ITimeline> timeline;
    if (FAILED(runtime_.activate(String(runtime_, kTimelineClass).get(), object.out())) ||
        FAILED(object->QueryInterface(ITimeline::kId, timeline.outVoid()))) {
      return;
    }
    const double end = state.open ? state.duration : 0;
    timeline->put_StartTime(toTime(0));
    timeline->put_MinSeekTime(toTime(0));
    timeline->put_Position(toTime(std::min(state.position, end)));
    timeline->put_MaxSeekTime(toTime(end));
    timeline->put_EndTime(toTime(end));
    controls2_->UpdateTimelineProperties(timeline.get());
  }

  const Runtime& runtime_;
  HWND window_ = nullptr;
  Com<IControls> controls_;
  Com<IControls2> controls2_;
  EventRegistrationToken buttonToken_{};
  EventRegistrationToken seekToken_{};
  bool enabled_ = false;
  std::wstring title_;
};

}  // namespace

void SystemMedia::Listener::send(const Event& event) {
  std::lock_guard<std::mutex> lock(mutex);
  if (notify) notify(event);
}

SystemMedia::SystemMedia(std::function<void(const Event&)> notify)
    : listener_(std::make_shared<Listener>()) {
  listener_->notify = std::move(notify);
}

SystemMedia::~SystemMedia() {
  {
    std::lock_guard<std::mutex> lock(listener_->mutex);
    listener_->notify = nullptr;
  }
  if (thread_.joinable()) {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      quit_ = true;
    }
    SetEvent(wake_);
    thread_.join();
  }
  if (wake_) CloseHandle(wake_);
}

void SystemMedia::update(const State& state) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    pending_ = state;
  }
  if (!wake_) {
    if (!state.enabled) return;
    wake_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!wake_) return;
    try {
      thread_ = std::thread([this] { run(); });
    } catch (const std::system_error&) {
      return;
    }
  }
  SetEvent(wake_);
}

void SystemMedia::run() {
  Runtime runtime;
  if (!runtime.load() || FAILED(runtime.initialize(RO_INIT_SINGLETHREADED))) return;
  {
    Session session(runtime, listener_);
    while (session.isValid()) {
      MsgWaitForMultipleObjects(1, &wake_, FALSE, INFINITE, QS_ALLINPUT);
      MSG message;
      while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
      std::optional<State> state;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        if (quit_) break;
        state = std::exchange(pending_, std::nullopt);
      }
      if (state) active_ = session.apply(*state);
    }
    active_ = false;
  }
  runtime.uninitialize();
}

}  // namespace chobi
