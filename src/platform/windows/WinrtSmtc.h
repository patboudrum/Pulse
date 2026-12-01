#pragma once

// The System Media Transport Controls, through C++/WinRT, with nothing of Qt in the interface: the
// WinRT headers and Qt's keyword macros do not mix well, so this file and its .cpp know only the
// standard library. `WinrtSmtcBackend` is the Qt-facing wrapper; the rules are in `SmtcSession`.
// Windows only.

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace pulse::platform::winsmtc {

enum class Status { Closed, Stopped, Playing, Paused };
enum class Button { Play, Pause, Stop, Next, Previous };
enum class Repeat { Off, Track, All };

struct Display {
    Status status = Status::Closed;
    bool canPlay = false;
    bool canPause = false;
    bool canStop = false;
    bool canNext = false;
    bool canPrevious = false;
    std::wstring title;
    std::wstring artist;
    std::wstring albumTitle;
    std::wstring albumArtist;
    std::vector<std::wstring> genres;
    std::uint32_t trackNumber = 0;
    std::wstring artUrl; ///< a `file:///` URL, or empty
    Repeat repeat = Repeat::Off;
    bool shuffle = false;
};

struct Timeline {
    std::int64_t lengthUs = 0;
    std::int64_t positionUs = 0;
    bool canSeek = false;
};

/// What the user did in the flyout. Called from a thread of Windows' choosing.
struct Callbacks {
    std::function<void(Button)> button;
    std::function<void(std::int64_t)> position; ///< microseconds
    std::function<void(Repeat)> repeat;
    std::function<void(bool)> shuffle;
};

class Controls {
public:
    Controls();
    ~Controls();
    Controls(const Controls&) = delete;
    Controls& operator=(const Controls&) = delete;

    /// Takes the transport controls of the window @p hwnd (an `HWND`). False if Windows refuses.
    bool attach(void* hwnd, Callbacks callbacks);
    [[nodiscard]] bool attached() const;

    /// Neither throws: a refusal of Windows is dropped (the player must not depend on it).
    void setDisplay(const Display& display) noexcept;
    void setTimeline(const Timeline& timeline) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace pulse::platform::winsmtc
