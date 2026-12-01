#include "platform/windows/WinrtSmtcBackend.h"

#include "platform/windows/WinrtSmtc.h"

#include <QCoreApplication>
#include <QMetaObject>

namespace pulse::platform {

namespace {

std::wstring ws(const QString& s) {
    return s.toStdWString();
}

winsmtc::Display toWin(const SmtcDisplay& d) {
    winsmtc::Display w;
    switch (d.status) {
    case SmtcStatus::Closed:
        w.status = winsmtc::Status::Closed;
        break;
    case SmtcStatus::Stopped:
        w.status = winsmtc::Status::Stopped;
        break;
    case SmtcStatus::Playing:
        w.status = winsmtc::Status::Playing;
        break;
    case SmtcStatus::Paused:
        w.status = winsmtc::Status::Paused;
        break;
    }
    w.canPlay = d.canPlay;
    w.canPause = d.canPause;
    w.canStop = d.canStop;
    w.canNext = d.canNext;
    w.canPrevious = d.canPrevious;
    w.title = ws(d.title);
    w.artist = ws(d.artist);
    w.albumTitle = ws(d.albumTitle);
    w.albumArtist = ws(d.albumArtist);
    for (const QString& genre : d.genres) {
        w.genres.push_back(ws(genre));
    }
    w.trackNumber = static_cast<std::uint32_t>(d.trackNumber < 0 ? 0 : d.trackNumber);
    w.artUrl = ws(d.artUrl);
    switch (d.repeat) {
    case MediaRepeat::Off:
        w.repeat = winsmtc::Repeat::Off;
        break;
    case MediaRepeat::Track:
        w.repeat = winsmtc::Repeat::Track;
        break;
    case MediaRepeat::All:
        w.repeat = winsmtc::Repeat::All;
        break;
    }
    w.shuffle = d.shuffle;
    return w;
}

} // namespace

WinrtSmtcBackend::WinrtSmtcBackend(QObject* parent) : SmtcBackend(parent) {}

WinrtSmtcBackend::~WinrtSmtcBackend() = default;

void WinrtSmtcBackend::attach(QWindow* window) {
    if (m_window || window == nullptr) {
        return;
    }
    m_window = window;
    // The handle is only taken once the window is on screen (`winId()` would create the native
    // window early), and again if it changes.
    connect(window, &QWindow::visibleChanged, this, [this](bool visible) {
        if (visible) {
            bind();
        }
    });
    if (window->isVisible()) {
        bind();
    }
}

void WinrtSmtcBackend::bind() {
    if (!m_window) {
        return;
    }
    const WId handle = m_window->winId();
    if (handle == m_handle && m_controls && m_controls->attached()) {
        return;
    }
    m_handle = handle;
    m_controls.reset(); // lets go of the old handle's controls

    // Windows calls from a thread of its own; every request is posted to the GUI thread, and
    // dropped if this object is gone by then.
    const QPointer<WinrtSmtcBackend> self(this);
    auto post = [self](std::function<void(WinrtSmtcBackend&)> fn) {
        QCoreApplication* app = QCoreApplication::instance();
        if (app == nullptr) {
            return;
        }
        QMetaObject::invokeMethod(
            app,
            [self, fn = std::move(fn)] {
                if (self) {
                    fn(*self);
                }
            },
            Qt::QueuedConnection);
    };

    winsmtc::Callbacks callbacks;
    callbacks.button = [post](winsmtc::Button b) {
        SmtcButton button = SmtcButton::Play;
        switch (b) {
        case winsmtc::Button::Play:
            button = SmtcButton::Play;
            break;
        case winsmtc::Button::Pause:
            button = SmtcButton::Pause;
            break;
        case winsmtc::Button::Stop:
            button = SmtcButton::Stop;
            break;
        case winsmtc::Button::Next:
            button = SmtcButton::Next;
            break;
        case winsmtc::Button::Previous:
            button = SmtcButton::Previous;
            break;
        }
        post([button](WinrtSmtcBackend& me) { emit me.buttonPressed(button); });
    };
    callbacks.position = [post](std::int64_t us) {
        post([us](WinrtSmtcBackend& me) { emit me.positionRequested(static_cast<qint64>(us)); });
    };
    callbacks.repeat = [post](winsmtc::Repeat r) {
        MediaRepeat repeat = MediaRepeat::Off;
        if (r == winsmtc::Repeat::Track) {
            repeat = MediaRepeat::Track;
        } else if (r == winsmtc::Repeat::All) {
            repeat = MediaRepeat::All;
        }
        post([repeat](WinrtSmtcBackend& me) { emit me.repeatRequested(repeat); });
    };
    callbacks.shuffle = [post](bool shuffle) {
        post([shuffle](WinrtSmtcBackend& me) { emit me.shuffleRequested(shuffle); });
    };

    auto controls = std::make_unique<winsmtc::Controls>();
    if (!controls->attach(reinterpret_cast<void*>(handle), std::move(callbacks))) {
        return;
    }
    m_controls = std::move(controls);
    // What was set before the controls existed.
    m_controls->setDisplay(toWin(m_display));
    m_controls->setTimeline({m_timeline.lengthUs, m_timeline.positionUs, m_timeline.canSeek});
}

bool WinrtSmtcBackend::available() const {
    return m_controls && m_controls->attached();
}

void WinrtSmtcBackend::setDisplay(const SmtcDisplay& display) {
    m_display = display;
    if (m_controls) {
        m_controls->setDisplay(toWin(display));
    }
}

void WinrtSmtcBackend::setTimeline(const SmtcTimeline& timeline) {
    m_timeline = timeline;
    if (m_controls) {
        m_controls->setTimeline({timeline.lengthUs, timeline.positionUs, timeline.canSeek});
    }
}

} // namespace pulse::platform
