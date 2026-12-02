#pragma once

#include "audio/AudioEngine.h"
#include "metadata/TagReader.h"
#include "playback/PlayQueue.h"
#include "playlist/MediaFiles.h"
#include "playlist/PlaylistFile.h"

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

#include <QtQml/qqmlregistration.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

class QJSEngine;
class QQmlEngine;

namespace pulse::ui {

/// QML-facing playback controller (singleton `PlayerController`, module `Pulse.Ui`): wraps the
/// audio engine and the play queue, polls the engine while playing and exposes everything as
/// notifying properties.
///
/// The controller owns the *queue* — the list of files to play and the order they are played in
/// (next / previous, shuffle, repeat). While a track plays it asks the engine to prepare the one
/// that follows, so tracks are chained without a gap; if that is not possible (file that cannot be
/// opened, queue edited at the last moment) it falls back to loading the next track when the
/// current one ends. The playlist of step 5 will feed this queue.
///
/// Like `LanguageManager`, it is created by the application (`main`) and handed to QML through
/// `create`; it is deliberately not default-constructible.
class PlayerController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    /// Playback position in seconds.
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    /// Length in seconds (0 when unknown or nothing loaded).
    Q_PROPERTY(double duration READ duration NOTIFY mediaChanged)
    /// Volume knob position, 0..1. The engine's gain is the *square* of it (`gainForVolume`), so
    /// that equal steps of the knob sound like roughly equal steps of loudness: the lower half of a
    /// linear knob would otherwise hold almost no audible change.
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    /// Silences the output without touching the volume knob, so unmuting restores the same level.
    /// Not persisted: the application always starts audible.
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY mutedChanged)
    /// Stereo balance, -1 (left) .. +1 (right).
    Q_PROPERTY(double balance READ balance WRITE setBalance NOTIFY balanceChanged)
    Q_PROPERTY(bool hasMedia READ hasMedia NOTIFY mediaChanged)
    /// Local path of the loaded file ("" when none).
    Q_PROPERTY(QString source READ source NOTIFY mediaChanged)
    /// Title tag of the loaded file, or its file name when it has none ("" when nothing is loaded).
    Q_PROPERTY(QString title READ title NOTIFY mediaChanged)
    Q_PROPERTY(QString artist READ artist NOTIFY mediaChanged)
    Q_PROPERTY(QString album READ album NOTIFY mediaChanged)
    /// Technical properties of the loaded *file* (0 when unknown): average kbps, Hz, channel count.
    Q_PROPERTY(int bitrate READ bitrate NOTIFY mediaChanged)
    Q_PROPERTY(int sampleRate READ sampleRate NOTIFY mediaChanged)
    Q_PROPERTY(int channels READ channels NOTIFY mediaChanged)
    /// Play the queue in random order (each track once per cycle).
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY shuffleChanged)
    Q_PROPERTY(RepeatMode repeat READ repeat WRITE setRepeat NOTIFY repeatChanged)
    /// Number of tracks in the queue, and index of the loaded one (-1 when none).
    Q_PROPERTY(int queueLength READ queueLength NOTIFY queueChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY queueChanged)
    /// Whether the "next" command has somewhere to go (false on the last track, repeat off).
    Q_PROPERTY(bool hasNext READ hasNext NOTIFY queueChanged)
    /// Last error, already translated ("" when none). Cleared by the next successful open.
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)
    /// False when no audio output could be opened.
    Q_PROPERTY(bool audioAvailable READ audioAvailable NOTIFY audioAvailableChanged)
    /// The audio outputs to choose from: a list of `{ id, name, isDefault }`. The first entry,
    /// with an empty id, is "System default". Refreshed by `refreshOutputDevices()`.
    Q_PROPERTY(QVariantList outputDevices READ outputDevices NOTIFY outputDevicesChanged)
    /// Id of the output in use; empty when following the system default.
    Q_PROPERTY(QString outputDevice READ outputDevice NOTIFY outputDeviceChanged)
    /// True when the output asked for at start-up was not found and the system default plays
    /// instead.
    Q_PROPERTY(bool outputFallback READ outputFallback NOTIFY outputDeviceChanged)

public:
    enum State { Stopped, Playing, Paused };
    Q_ENUM(State)
    enum RepeatMode { RepeatOff, RepeatAll, RepeatOne };
    Q_ENUM(RepeatMode)

    explicit PlayerController(std::unique_ptr<audio::AudioEngine> engine,
                              QObject* parent = nullptr);
    ~PlayerController() override;

    /// The engine this controller drives (for the analysis stage, which taps its audio). Valid for
    /// the controller's lifetime; everything that changes playback goes through the controller.
    [[nodiscard]] audio::AudioEngine& engine() { return *m_engine; }

    /// How long nothing may play before the output device rests (see `AudioEngine::parkOutput`).
    /// 5 s by default; a test shortens it.
    void setParkDelayMs(int ms) { m_parkTimer.setInterval(ms); }

    /// Singleton factory used by the QML engine: returns the application instance.
    static PlayerController* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] State state() const { return m_state; }
    [[nodiscard]] double position() const { return m_position; }
    [[nodiscard]] double duration() const { return m_duration; }
    [[nodiscard]] double volume() const;
    [[nodiscard]] bool muted() const { return m_muted; }
    [[nodiscard]] double balance() const;
    /// Linear gain the engine applies for a knob position (clamped to 0..1): 0.5 → 0.25 (−12 dB),
    /// 0.1 → 0.01 (−40 dB).
    [[nodiscard]] static double gainForVolume(double volume);
    [[nodiscard]] bool hasMedia() const { return m_engine->hasMedia(); }
    [[nodiscard]] QString source() const { return m_source; }
    /// The tags of the loaded file as read (empty text where there are none), unlike `title()`,
    /// which falls back to the file's name.
    [[nodiscard]] const metadata::TrackMetadata& metadata() const { return m_meta; }
    [[nodiscard]] QString title() const;
    [[nodiscard]] QString artist() const;
    [[nodiscard]] QString album() const;
    [[nodiscard]] int bitrate() const { return m_meta.bitrateKbps; }
    [[nodiscard]] int sampleRate() const { return m_meta.sampleRateHz; }
    [[nodiscard]] int channels() const { return m_meta.channels; }
    [[nodiscard]] QString errorString() const { return m_error; }
    [[nodiscard]] bool audioAvailable() const { return m_engine->isReady(); }
    [[nodiscard]] QVariantList outputDevices() const { return m_outputDevices; }
    [[nodiscard]] QString outputDevice() const;
    [[nodiscard]] bool outputFallback() const { return m_engine->outputFallback(); }

    [[nodiscard]] bool shuffle() const { return m_queue.shuffle(); }
    [[nodiscard]] RepeatMode repeat() const;
    [[nodiscard]] int queueLength() const { return static_cast<int>(m_tracks.size()); }
    [[nodiscard]] int currentIndex() const;
    [[nodiscard]] bool hasNext() const;

    void setVolume(double volume);
    void setMuted(bool muted);
    void setBalance(double balance);
    void setShuffle(bool enabled);
    void setRepeat(RepeatMode mode);

    /// Loads a local file (`file:` URL or plain path) as a one-track queue; returns false and sets
    /// `errorString` on failure. Playback and queue are untouched when loading fails.
    Q_INVOKABLE bool open(const QUrl& file);
    /// Replaces the queue by @p files and loads the one at @p startIndex (without playing it).
    /// Same failure behaviour as `open`.
    Q_INVOKABLE bool setQueue(const QList<QUrl>& files, int startIndex = 0);
    /// Appends files to the queue; what is loaded and playing is not affected.
    Q_INVOKABLE void enqueue(const QList<QUrl>& files);
    /// Replaces the queue by the files behind @p sources (local files and folders, see
    /// `playlist::expandPaths`) and starts playing the first. With @p audioOnly an explicit file
    /// without an audio extension is left out (drops). Returns false, with `errorString` set, when
    /// there is nothing to play or the first track cannot be loaded; the queue is then untouched.
    Q_INVOKABLE bool openMedia(const QList<QUrl>& sources, bool audioOnly = false);
    /// Appends the files behind @p sources to the queue (same expansion as `openMedia`); returns
    /// how many were added. When nothing was loaded yet, the first added track starts playing;
    /// otherwise what plays is not affected. Sets `errorString` when nothing could be added, or
    /// when the folder scan was cut short.
    Q_INVOKABLE int addMedia(const QList<QUrl>& sources, bool audioOnly = false);
    /// Local path (or URL text) of the queue entry at @p index; empty when out of range.
    Q_INVOKABLE QString trackPath(int index) const;
    /// All the queue entries, in list order.
    [[nodiscard]] QStringList trackPaths() const { return m_tracks; }
    /// Puts @p paths in the queue *without loading anything* — the list the user left at the last
    /// run. Does nothing while a track is loaded or when @p paths is empty. Unlike `openMedia`
    /// the files are not looked at: one that is gone only fails when its turn comes.
    void restoreTracks(const QStringList& paths);
    /// Writes @p entries (the queue, with the titles and lengths the caller knows) to the playlist
    /// file @p file; the format follows its extension (.m3u, .m3u8, .pls; M3U8 otherwise). False,
    /// with `errorString` set, when it cannot be written.
    bool savePlaylist(const QUrl& file, const QList<playlist::PlaylistEntry>& entries);
    /// Takes the entries at @p rows (any order, duplicates and out-of-range numbers ignored) out of
    /// the queue. Removing the track that is loaded does not interrupt it: it plays on until it
    /// ends or is stopped, and what follows is what followed it in the queue.
    Q_INVOKABLE void removeTracks(const QList<int>& rows);
    /// Rearranges the queue: @p permutation holds, for every new position, the old index of the
    /// entry that goes there (it must contain every index once, else nothing happens and false is
    /// returned). Playback is not affected; the loaded track keeps being the current one.
    Q_INVOKABLE bool reorderTracks(const QList<int>& permutation);
    /// Loads the queue entry at @p index and plays it. False (queue unchanged) if it cannot be
    /// loaded.
    Q_INVOKABLE bool playIndex(int index);
    /// Moves to the next track, skipping those that cannot be loaded; keeps playing if it was
    /// playing. With repeat off, does nothing on the last track.
    Q_INVOKABLE void next();
    /// Restarts the current track when it has played for more than a few seconds (or has no
    /// predecessor), otherwise moves to the previous track.
    Q_INVOKABLE void previous();
    /// Starts playback; with nothing loaded yet, starts the queue from its first track.
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void togglePlayPause();
    Q_INVOKABLE void stop();
    /// Seeks to @p seconds.
    Q_INVOKABLE void seek(double seconds);

    /// Re-reads the list of audio outputs (call it when the list is about to be shown: devices
    /// come and go). Blocks briefly.
    Q_INVOKABLE void refreshOutputDevices();
    /// Plays on the output @p id (an entry of `outputDevices`; empty: system default), also while
    /// playing: the track keeps its position and play / pause state, with a short interruption.
    /// On failure the previous output stays in use, `errorString` says why, and false is returned.
    Q_INVOKABLE bool setOutputDevice(const QString& id);

signals:
    void stateChanged();
    void positionChanged();
    /// The user (or the desktop's media controls) moved the position to @p seconds: a jump, unlike
    /// `positionChanged`, which is also the track playing on.
    void seeked(double seconds);
    void mediaChanged();
    void volumeChanged();
    void mutedChanged();
    void balanceChanged();
    void shuffleChanged();
    void repeatChanged();
    /// The queue, the loaded track's index, or what "next" would do changed.
    void queueChanged();
    void errorChanged();
    void audioAvailableChanged();
    void outputDevicesChanged();
    /// The output in use (or whether it is a fallback) changed, for whatever reason.
    void outputDeviceChanged();
    /// The user chose output @p id with `setOutputDevice`, and it is now in use. Unlike
    /// `outputDeviceChanged` this is not raised when the engine falls back by itself (e.g. the
    /// device was unplugged), so it is the signal to persist the choice from.
    void outputDeviceChosen(const QString& id);
    /// The end of the queue was reached: playback stopped and rewound (never raised between two
    /// tracks of the queue).
    void finished();
    /// What happened to the list itself, for the views of it (raised before `queueChanged`):
    /// the whole list was replaced / @p count entries were added from row @p first / the entries
    /// at @p rows (ascending, as they were numbered before) were removed / the entries were
    /// rearranged (@p permutation as in `reorderTracks`).
    void tracksReset();
    void tracksInserted(int first, int count);
    void tracksRemoved(const QList<int>& rows);
    void tracksReordered(const QList<int>& permutation);

private:
    /// Which engine track a queue entry stands for (see `AudioEngine::currentSerial`).
    /// `index` is -1 for a track that was taken out of the queue while it was loaded or prepared
    /// (it still plays; `path` says what it is).
    struct TrackRef {
        std::uint64_t serial = 0;
        int index = -1;
        QString path;
    };

    void refresh();
    void setError(const QString& message);
    /// The local files and folders behind @p sources, expanded; sets `errorString` when there are
    /// none.
    playlist::ExpandResult expandSources(const QList<QUrl>& sources, bool audioOnly);
    /// Says so (in `errorString`) when a folder scan was cut short by its limit, or when entries of
    /// a playlist file could not be added.
    void reportOutcome(const playlist::ExpandResult& found);
    [[nodiscard]] static QList<QUrl> toUrls(const QStringList& files);
    /// Loads queue entry @p index into the engine (the queue must already point at it).
    bool activate(std::size_t index);
    /// Moves the queue forward (skipping unloadable tracks) and loads the result; restores the
    /// queue and returns false if nothing could be loaded.
    bool advanceAndLoad(playback::Advance how, bool play);
    /// Shows the track the engine is now playing and refreshes tags, duration and queue state.
    void showTrack(const QString& path);
    /// Applies a change of the queue to the bookkeeping of the loaded / previous / prepared track
    /// (@p newIndex maps an old index to its new one, or -1 when the entry is gone).
    template <typename Map> void renumberRefs(Map newIndex);
    /// Notices that playback crossed into the prepared track (or back into the previous one after
    /// a seek) and updates queue and metadata accordingly.
    void syncTrack();
    /// Tells the engine which track must follow the current one without a gap.
    void scheduleNext();
    /// Brings queue bookkeeping and the UI back in line after the engine rebuilt its pipeline for a
    /// new output (the track keeps its serial; the prepared one was dropped).
    void afterDeviceChange(const audio::DeviceResult& result);
    /// The output stopped by itself: carry on with the system default.
    void recoverLostOutput();

    std::unique_ptr<audio::AudioEngine> m_engine;
    double m_volume = 1.0; ///< knob position; the engine starts at gain 1 (= knob 1)
    bool m_muted = false;
    QTimer m_timer;     ///< runs only while playing
    QTimer m_parkTimer; ///< single shot: the pause has lasted, the output device may rest
    State m_state = Stopped;
    double m_position = 0.0;
    double m_duration = 0.0;
    QString m_source;
    metadata::TrackMetadata m_meta; ///< tags of the loaded file (empty when unreadable)
    QString m_error;

    QStringList m_tracks; ///< local paths, in list order
    playback::PlayQueue m_queue;
    std::uint64_t m_serial = 0; ///< last engine track serial seen
    TrackRef m_here;            ///< track being heard
    TrackRef m_before; ///< the one it replaced (a seek in the last moments can go back to it)
    TrackRef m_after;  ///< prepared next track, if any

    QVariantList m_outputDevices;
    QString m_activeDevice; ///< last `outputDevice` published
    bool m_audioAvailable = false;
    bool m_activeFallback = false;
    QElapsedTimer m_lastRecovery; ///< guards against a device that keeps dying
};

} // namespace pulse::ui
