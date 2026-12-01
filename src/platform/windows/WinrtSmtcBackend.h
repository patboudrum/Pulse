#pragma once

#include "platform/SmtcBackend.h"

#include <QPointer>
#include <QWindow>

#include <memory>

namespace pulse::platform {

namespace winsmtc {
class Controls;
}

/// The System Media Transport Controls of Windows 10 / 11, for `SmtcSession`. They belong to a
/// window: `attach` is given the main one, and the controls are taken as soon as it is shown (and
/// again if Windows gave it a new handle). Until then nothing is available and what is set is kept
/// for later. Windows reports the buttons from a thread of its own; they are re-posted here to the
/// GUI thread. Windows only.
class WinrtSmtcBackend : public SmtcBackend {
    Q_OBJECT

public:
    explicit WinrtSmtcBackend(QObject* parent = nullptr);
    ~WinrtSmtcBackend() override;

    /// The window whose handle the controls hang on. Call once, when it exists.
    void attach(QWindow* window);

    [[nodiscard]] bool available() const override;
    void setDisplay(const SmtcDisplay& display) override;
    void setTimeline(const SmtcTimeline& timeline) override;

private:
    void bind();

    QPointer<QWindow> m_window;
    WId m_handle = 0;
    std::unique_ptr<winsmtc::Controls> m_controls;
    SmtcDisplay m_display;
    SmtcTimeline m_timeline;
};

} // namespace pulse::platform
