// C++/WinRT side of the System Media Transport Controls (phase 10.3, ADR-0047). No Qt in this file.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

// clang-format off: the order matters here (windows.h and unknwn.h before the WinRT headers).
#include "platform/windows/WinrtSmtc.h"

#include <windows.h>
#include <unknwn.h>

// The Windows headers are not ours: their warnings are not ours to fix.
#pragma warning(push, 0)
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Storage.Streams.h>

#include <systemmediatransportcontrolsinterop.h>
#pragma warning(pop)
// clang-format on

namespace pulse::platform::winsmtc {

namespace wm = winrt::Windows::Media;
namespace wf = winrt::Windows::Foundation;

namespace {

winrt::hstring hs(const std::wstring& s) {
    return winrt::hstring(s);
}

wf::TimeSpan ticksOfMicros(std::int64_t us) {
    // A TimeSpan counts 100 ns.
    return wf::TimeSpan{us < 0 ? 0 : us * 10};
}

wm::MediaPlaybackStatus toPlaybackStatus(Status s) {
    switch (s) {
    case Status::Playing:
        return wm::MediaPlaybackStatus::Playing;
    case Status::Paused:
        return wm::MediaPlaybackStatus::Paused;
    case Status::Stopped:
        return wm::MediaPlaybackStatus::Stopped;
    case Status::Closed:
        break;
    }
    return wm::MediaPlaybackStatus::Closed;
}

wm::MediaPlaybackAutoRepeatMode toAutoRepeat(Repeat r) {
    switch (r) {
    case Repeat::Track:
        return wm::MediaPlaybackAutoRepeatMode::Track;
    case Repeat::All:
        return wm::MediaPlaybackAutoRepeatMode::List;
    case Repeat::Off:
        break;
    }
    return wm::MediaPlaybackAutoRepeatMode::None;
}

} // namespace

struct Controls::Impl {
    wm::SystemMediaTransportControls smtc{nullptr};
    Callbacks callbacks;
    wm::SystemMediaTransportControls::ButtonPressed_revoker buttonRevoker;
    wm::SystemMediaTransportControls::PlaybackPositionChangeRequested_revoker positionRevoker;
    wm::SystemMediaTransportControls::AutoRepeatModeChangeRequested_revoker repeatRevoker;
    wm::SystemMediaTransportControls::ShuffleEnabledChangeRequested_revoker shuffleRevoker;
};

Controls::Controls() : m_impl(std::make_unique<Impl>()) {}

Controls::~Controls() {
    if (!m_impl->smtc) {
        return;
    }
    try {
        // Nothing may arrive for an object that is going away, and the flyout lets go of PULSE.
        m_impl->buttonRevoker.revoke();
        m_impl->positionRevoker.revoke();
        m_impl->repeatRevoker.revoke();
        m_impl->shuffleRevoker.revoke();
        m_impl->smtc.IsEnabled(false);
    } catch (...) {
    }
}

bool Controls::attached() const {
    return static_cast<bool>(m_impl->smtc);
}

bool Controls::attach(void* hwnd, Callbacks callbacks) {
    if (hwnd == nullptr || m_impl->smtc) {
        return false;
    }
    try {
        try {
            winrt::init_apartment(winrt::apartment_type::single_threaded);
        } catch (const winrt::hresult_error&) {
            // The thread already has another kind of apartment (Qt's own): that is as good.
        }
        m_impl->callbacks = std::move(callbacks);
        auto interop = winrt::get_activation_factory<wm::SystemMediaTransportControls,
                                                     ISystemMediaTransportControlsInterop>();
        wm::SystemMediaTransportControls smtc{nullptr};
        winrt::check_hresult(interop->GetForWindow(
            static_cast<HWND>(hwnd), winrt::guid_of<wm::SystemMediaTransportControls>(),
            winrt::put_abi(smtc)));

        Impl* impl = m_impl.get();
        impl->buttonRevoker = smtc.ButtonPressed(
            winrt::auto_revoke,
            [impl](const wm::SystemMediaTransportControls&,
                   const wm::SystemMediaTransportControlsButtonPressedEventArgs& args) {
                try {
                    if (!impl->callbacks.button) {
                        return;
                    }
                    switch (args.Button()) {
                    case wm::SystemMediaTransportControlsButton::Play:
                        impl->callbacks.button(Button::Play);
                        break;
                    case wm::SystemMediaTransportControlsButton::Pause:
                        impl->callbacks.button(Button::Pause);
                        break;
                    case wm::SystemMediaTransportControlsButton::Stop:
                        impl->callbacks.button(Button::Stop);
                        break;
                    case wm::SystemMediaTransportControlsButton::Next:
                        impl->callbacks.button(Button::Next);
                        break;
                    case wm::SystemMediaTransportControlsButton::Previous:
                        impl->callbacks.button(Button::Previous);
                        break;
                    default:
                        break; // record, fast forward, rewind, channels: not for a music player
                    }
                } catch (...) {
                }
            });
        impl->positionRevoker = smtc.PlaybackPositionChangeRequested(
            winrt::auto_revoke, [impl](const wm::SystemMediaTransportControls&,
                                       const wm::PlaybackPositionChangeRequestedEventArgs& args) {
                try {
                    if (impl->callbacks.position) {
                        // Ticks of 100 ns to microseconds.
                        impl->callbacks.position(args.RequestedPlaybackPosition().count() / 10);
                    }
                } catch (...) {
                }
            });
        impl->repeatRevoker = smtc.AutoRepeatModeChangeRequested(
            winrt::auto_revoke, [impl](const wm::SystemMediaTransportControls&,
                                       const wm::AutoRepeatModeChangeRequestedEventArgs& args) {
                try {
                    if (!impl->callbacks.repeat) {
                        return;
                    }
                    switch (args.RequestedAutoRepeatMode()) {
                    case wm::MediaPlaybackAutoRepeatMode::Track:
                        impl->callbacks.repeat(Repeat::Track);
                        break;
                    case wm::MediaPlaybackAutoRepeatMode::List:
                        impl->callbacks.repeat(Repeat::All);
                        break;
                    default:
                        impl->callbacks.repeat(Repeat::Off);
                        break;
                    }
                } catch (...) {
                }
            });
        impl->shuffleRevoker = smtc.ShuffleEnabledChangeRequested(
            winrt::auto_revoke, [impl](const wm::SystemMediaTransportControls&,
                                       const wm::ShuffleEnabledChangeRequestedEventArgs& args) {
                try {
                    if (impl->callbacks.shuffle) {
                        impl->callbacks.shuffle(args.RequestedShuffleEnabled());
                    }
                } catch (...) {
                }
            });
        m_impl->smtc = smtc;
        return true;
    } catch (...) {
        m_impl->buttonRevoker.revoke();
        m_impl->positionRevoker.revoke();
        m_impl->repeatRevoker.revoke();
        m_impl->shuffleRevoker.revoke();
        m_impl->smtc = nullptr;
        return false;
    }
}

void Controls::setDisplay(const Display& d) noexcept {
    if (!m_impl->smtc) {
        return;
    }
    try {
        const wm::SystemMediaTransportControls& smtc = m_impl->smtc;
        const bool open = d.status != Status::Closed;
        smtc.IsEnabled(open);
        smtc.IsPlayEnabled(d.canPlay);
        smtc.IsPauseEnabled(d.canPause);
        smtc.IsStopEnabled(d.canStop);
        smtc.IsNextEnabled(d.canNext);
        smtc.IsPreviousEnabled(d.canPrevious);
        smtc.IsFastForwardEnabled(false);
        smtc.IsRewindEnabled(false);

        wm::SystemMediaTransportControlsDisplayUpdater updater = smtc.DisplayUpdater();
        if (open) {
            // The type first: setting it clears the properties of the other one.
            updater.Type(wm::MediaPlaybackType::Music);
            wm::MusicDisplayProperties music = updater.MusicProperties();
            music.Title(hs(d.title));
            music.Artist(hs(d.artist));
            music.AlbumTitle(hs(d.albumTitle));
            music.AlbumArtist(hs(d.albumArtist));
            music.TrackNumber(d.trackNumber);
            auto genres = music.Genres();
            genres.Clear();
            for (const std::wstring& genre : d.genres) {
                genres.Append(hs(genre));
            }
            if (d.artUrl.empty()) {
                updater.Thumbnail(
                    winrt::Windows::Storage::Streams::RandomAccessStreamReference{nullptr});
            } else {
                updater.Thumbnail(
                    winrt::Windows::Storage::Streams::RandomAccessStreamReference::CreateFromUri(
                        wf::Uri(hs(d.artUrl))));
            }
        } else {
            updater.ClearAll();
        }
        updater.Update();

        smtc.PlaybackStatus(toPlaybackStatus(d.status));
        smtc.AutoRepeatMode(toAutoRepeat(d.repeat));
        smtc.ShuffleEnabled(d.shuffle);
    } catch (...) {
    }
}

void Controls::setTimeline(const Timeline& t) noexcept {
    if (!m_impl->smtc) {
        return;
    }
    try {
        wm::SystemMediaTransportControlsTimelineProperties props;
        props.StartTime(ticksOfMicros(0));
        props.MinSeekTime(ticksOfMicros(0));
        props.EndTime(ticksOfMicros(t.lengthUs));
        // No seeking: the slider is given no room to move.
        props.MaxSeekTime(ticksOfMicros(t.canSeek ? t.lengthUs : 0));
        props.Position(ticksOfMicros(t.positionUs));
        m_impl->smtc.UpdateTimelineProperties(props);
    } catch (...) {
    }
}

} // namespace pulse::platform::winsmtc
