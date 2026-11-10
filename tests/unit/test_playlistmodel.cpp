#include "audio/AudioEngine.h"
#include "playlist/PlaylistFile.h"
#include "ui/PlayerController.h"
#include "ui/PlaylistModel.h"

#include <QAbstractItemModelTester>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

#include <cstdint>
#include <memory>

using pulse::ui::PlayerController;
using pulse::ui::PlaylistModel;

namespace {

/// Minimal 16-bit stereo PCM WAV of silence.
QString writeSilentWav(const QTemporaryDir& dir, const QString& name, double seconds) {
    const auto frames = static_cast<std::uint32_t>(seconds * 44100);
    const std::uint32_t dataBytes = frames * 4;
    QByteArray wav;
    auto put32 = [&wav](std::uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            wav.append(static_cast<char>((v >> (8 * i)) & 0xFF));
        }
    };
    auto put16 = [&wav](std::uint16_t v) {
        wav.append(static_cast<char>(v & 0xFF));
        wav.append(static_cast<char>(v >> 8));
    };
    wav.append("RIFF");
    put32(36 + dataBytes);
    wav.append("WAVEfmt ");
    put32(16);
    put16(1);
    put16(2);
    put32(44100);
    put32(44100 * 4);
    put16(4);
    put16(16);
    wav.append("data");
    put32(dataBytes);
    wav.append(QByteArray(static_cast<qsizetype>(dataBytes), '\0'));
    const QString path = dir.filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qFatal("cannot create test file");
    }
    file.write(wav);
    return path;
}

QList<QUrl> urls(const QStringList& paths) {
    QList<QUrl> list;
    for (const QString& path : paths) {
        list.append(QUrl::fromLocalFile(path));
    }
    return list;
}

/// A controller + model pair on the null audio backend.
struct Fixture {
    Fixture() {
        pulse::audio::EngineOptions options;
        options.useNullBackend = true;
        player = std::make_unique<PlayerController>(
            std::make_unique<pulse::audio::AudioEngine>(options));
        model = std::make_unique<PlaylistModel>(*player);
    }
    ~Fixture() {
        model.reset(); // before the player it follows
    }
    /// The titles of all rows, in order.
    [[nodiscard]] QStringList titles() const {
        QStringList list;
        for (int row = 0; row < model->rowCount(); ++row) {
            list.append(model->data(model->index(row), PlaylistModel::TitleRole).toString());
        }
        return list;
    }
    [[nodiscard]] QList<bool> selection() const {
        QList<bool> list;
        for (int row = 0; row < model->rowCount(); ++row) {
            list.append(model->data(model->index(row), PlaylistModel::SelectedRole).toBool());
        }
        return list;
    }
    std::unique_ptr<PlayerController> player;
    std::unique_ptr<PlaylistModel> model;
};

} // namespace

class TestPlaylistModel : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void startsEmpty();
    void listsTheQueueByFileNameWithItsDuration();
    void titlesComeFromTheTags();
    void followsTheQueueThroughEveryEdit();
    void clickSelectsTogglesAndExtends();
    void selectAllAndClear();
    void selectionFollowsItsRowsThroughRemoval();
    void insertingAndResettingKeepOrDropTheSelection();
    void removeSelectedTakesTheRowsOutOfTheQueue();
    void moveSelectedKeepsTheirOrderAndSelection();
    void moveSelectedIntoItselfChangesNothing();
    void moveSelectedWithoutSelectionDoesNothing();
    void currentRowFollowsTheLoadedTrack();
    void removingTheLoadedTrackClearsTheCurrentRow();
    void sortsByFileNameInNaturalCaseInsensitiveOrder();
    void sortsByPathFolderByFolder();
    void sortsByTitleFromTheTags();
    void sortsByDurationWithUnknownLengthsLast();
    void sortingKeepsEqualKeysInPlaceTheSelectionAndTheLoadedTrack();
    void sortingNeedsAtLeastTwoRows();
    void reverseTurnsTheListUpsideDown();
    void randomizeKeepsEveryTrackOnce();
    void totalTimeIsReadInTheBackgroundAndFollowsEdits();
    void saveWritesTitlesAndLengthsAndReadsBack();

private:
    QTemporaryDir m_dir;
    QStringList m_files; // t0 … t4: 0.4 s each, named a… e
    QString m_tagged;
};

void TestPlaylistModel::initTestCase() {
    QVERIFY(m_dir.isValid());
    for (const char* name : {"a", "b", "c", "d", "e"}) {
        m_files.append(writeSilentWav(m_dir, QString("%1.wav").arg(name), 0.4));
    }
    m_tagged = QStringLiteral(PULSE_SOURCE_DIR "/tests/data/sine.mp3");
    QVERIFY(QFile::exists(m_tagged));
}

void TestPlaylistModel::startsEmpty() {
    Fixture f;
    QAbstractItemModelTester tester(f.model.get(),
                                    QAbstractItemModelTester::FailureReportingMode::QtTest);
    QCOMPARE(f.model->rowCount(), 0);
    QCOMPARE(f.model->count(), 0);
    QCOMPARE(f.model->selectedCount(), 0);
    QCOMPARE(f.model->currentRow(), -1);
    QVERIFY(!f.model->moveSelectedTo(0));
    f.model->removeSelected(); // nothing to do
}

void TestPlaylistModel::listsTheQueueByFileNameWithItsDuration() {
    Fixture f;
    QAbstractItemModelTester tester(f.model.get(),
                                    QAbstractItemModelTester::FailureReportingMode::QtTest);
    QVERIFY(f.player->setQueue(urls(m_files), 0));
    QCOMPARE(f.model->count(), 5);
    QCOMPARE(f.titles(), (QStringList{"a", "b", "c", "d", "e"})); // no tags: the file name
    const QModelIndex first = f.model->index(0);
    QVERIFY(qAbs(f.model->data(first, PlaylistModel::DurationRole).toDouble() - 0.4) < 0.05);
    QCOMPARE(f.model->data(first, PlaylistModel::PathRole).toString(), m_files[0]);
    QVERIFY(!f.model->data(first, PlaylistModel::SelectedRole).toBool());
    QVERIFY(f.model->data(first, PlaylistModel::CurrentRole).toBool());
    QVERIFY(!f.model->data(f.model->index(1), PlaylistModel::CurrentRole).toBool());
    QVERIFY(!f.model->data(f.model->index(9), PlaylistModel::TitleRole).isValid()); // out of range
}

void TestPlaylistModel::titlesComeFromTheTags() {
    Fixture f;
    QVERIFY(f.player->setQueue(urls({m_tagged}), 0));
    QCOMPARE(f.titles(), QStringList{QString::fromUtf8("Test Artist – Test Title Éloïse")});
    const double seconds = f.model->data(f.model->index(0), PlaylistModel::DurationRole).toDouble();
    QVERIFY(seconds > 0.5 && seconds < 1.5); // the fixture is a 1 s sine
}

void TestPlaylistModel::followsTheQueueThroughEveryEdit() {
    Fixture f;
    QAbstractItemModelTester tester(f.model.get(),
                                    QAbstractItemModelTester::FailureReportingMode::QtTest);
    QSignalSpy counts(f.model.get(), &PlaylistModel::countChanged);
    QVERIFY(f.player->setQueue(urls({m_files[0], m_files[1]}), 0));
    f.player->enqueue(urls({m_files[2], m_files[3]}));
    QCOMPARE(f.titles(), (QStringList{"a", "b", "c", "d"}));
    f.player->removeTracks({1, 2});
    QCOMPARE(f.titles(), (QStringList{"a", "d"}));
    f.player->enqueue(urls({m_files[4]}));
    QVERIFY(f.player->reorderTracks({2, 0, 1}));
    QCOMPARE(f.titles(), (QStringList{"e", "a", "d"}));
    QVERIFY(counts.count() >= 4);
    QCOMPARE(f.model->count(), f.player->queueLength());
    // A new queue replaces everything.
    QVERIFY(f.player->setQueue(urls({m_files[3]}), 0));
    QCOMPARE(f.titles(), QStringList{"d"});
}

void TestPlaylistModel::clickSelectsTogglesAndExtends() {
    Fixture f;
    QVERIFY(f.player->setQueue(urls(m_files), 0));
    QSignalSpy changed(f.model.get(), &PlaylistModel::selectionChanged);
    f.model->click(1);
    QCOMPARE(f.selection(), (QList<bool>{false, true, false, false, false}));
    QCOMPARE(f.model->selectedCount(), 1);
    f.model->click(3); // a plain click replaces the selection
    QCOMPARE(f.selection(), (QList<bool>{false, false, false, true, false}));
    f.model->click(1, true); // ctrl adds…
    QCOMPARE(f.selection(), (QList<bool>{false, true, false, true, false}));
    f.model->click(3, true); // …and removes
    QCOMPARE(f.selection(), (QList<bool>{false, true, false, false, false}));
    QCOMPARE(f.model->selectedRows(), QList<int>{1});

    // Shift extends from the last plain / ctrl click (row 3 above), stretching and shrinking.
    f.model->click(2);
    f.model->click(4, false, true);
    QCOMPARE(f.selection(), (QList<bool>{false, false, true, true, true}));
    f.model->click(0, false, true);
    QCOMPARE(f.selection(), (QList<bool>{true, true, true, false, false}));
    f.model->click(4, true, true); // ctrl + shift keeps what was selected and adds the range
    QCOMPARE(f.selection(), (QList<bool>{true, true, true, true, true}));
    QCOMPARE(f.model->selectedCount(), 5);

    const int before = static_cast<int>(changed.count());
    f.model->click(9); // out of range
    f.model->click(-1);
    QCOMPARE(changed.count(), before);
    f.model->click(4, false, true); // back to the range from the anchor (row 2) to row 4
    QCOMPARE(f.selection(), (QList<bool>{false, false, true, true, true}));
    const int settled = static_cast<int>(changed.count());
    f.model->click(4, false, true); // the same again: nothing to announce
    QCOMPARE(changed.count(), settled);
}

void TestPlaylistModel::selectAllAndClear() {
    Fixture f;
    QAbstractItemModelTester tester(f.model.get(),
                                    QAbstractItemModelTester::FailureReportingMode::QtTest);
    QVERIFY(f.player->setQueue(urls(m_files), 0));
    QSignalSpy changed(f.model.get(), &PlaylistModel::selectionChanged);
    f.model->selectAll();
    QCOMPARE(f.model->selectedCount(), 5);
    QCOMPARE(changed.count(), 1);
    f.model->selectAll(); // already so
    QCOMPARE(changed.count(), 1);
    f.model->clearSelection();
    QCOMPARE(f.model->selectedCount(), 0);
    QCOMPARE(changed.count(), 2);
    QCOMPARE(f.model->selectedRows(), QList<int>());
}

void TestPlaylistModel::selectionFollowsItsRowsThroughRemoval() {
    Fixture f;
    QAbstractItemModelTester tester(f.model.get(),
                                    QAbstractItemModelTester::FailureReportingMode::QtTest);
    QVERIFY(f.player->setQueue(urls(m_files), 0));
    f.model->click(1);
    f.model->click(3, true);
    f.player->removeTracks({0, 1}); // the selected b goes too
    QCOMPARE(f.titles(), (QStringList{"c", "d", "e"}));
    QCOMPARE(f.selection(), (QList<bool>{false, true, false})); // d is still selected
    QCOMPARE(f.model->selectedCount(), 1);
}

void TestPlaylistModel::insertingAndResettingKeepOrDropTheSelection() {
    Fixture f;
    QAbstractItemModelTester tester(f.model.get(),
                                    QAbstractItemModelTester::FailureReportingMode::QtTest);
    QVERIFY(f.player->setQueue(urls({m_files[0], m_files[1]}), 0));
    f.model->click(1);
    f.player->enqueue(urls({m_files[2]}));
    QCOMPARE(f.selection(), (QList<bool>{false, true, false})); // appending keeps it
    QVERIFY(f.player->setQueue(urls({m_files[3], m_files[4]}), 0));
    QCOMPARE(f.model->selectedCount(), 0); // a new list starts without one
}

void TestPlaylistModel::removeSelectedTakesTheRowsOutOfTheQueue() {
    Fixture f;
    QAbstractItemModelTester tester(f.model.get(),
                                    QAbstractItemModelTester::FailureReportingMode::QtTest);
    QVERIFY(f.player->setQueue(urls(m_files), 0));
    f.model->click(1);
    f.model->click(2, true);
    f.model->click(4, true);
    f.model->removeSelected();
    QCOMPARE(f.player->queueLength(), 2);
    QCOMPARE(f.titles(), (QStringList{"a", "d"}));
    QCOMPARE(f.model->selectedCount(), 0);
    f.model->removeSelected(); // nothing selected any more
    QCOMPARE(f.player->queueLength(), 2);
}

void TestPlaylistModel::moveSelectedKeepsTheirOrderAndSelection() {
    Fixture f;
    QAbstractItemModelTester tester(f.model.get(),
                                    QAbstractItemModelTester::FailureReportingMode::QtTest);
    QVERIFY(f.player->setQueue(urls(m_files), 0));
    f.model->click(1);
    f.model->click(2, false, true);      // b, c
    QVERIFY(f.model->moveSelectedTo(5)); // to the very end
    QCOMPARE(f.titles(), (QStringList{"a", "d", "e", "b", "c"}));
    QCOMPARE(f.selection(), (QList<bool>{false, false, false, true, true}));
    QVERIFY(f.model->moveSelectedTo(0)); // to the very top
    QCOMPARE(f.titles(), (QStringList{"b", "c", "a", "d", "e"}));
    QCOMPARE(f.selection(), (QList<bool>{true, true, false, false, false}));
    QVERIFY(f.model->moveSelectedTo(3)); // between a and d (slots count the rows before the move)
    QCOMPARE(f.titles(), (QStringList{"a", "b", "c", "d", "e"}));
    QCOMPARE(f.selection(), (QList<bool>{false, true, true, false, false}));

    // Scattered rows are gathered at the drop point, in their order.
    f.model->clearSelection();
    f.model->click(0);
    f.model->click(3, true);
    QVERIFY(f.model->moveSelectedTo(2));
    QCOMPARE(f.titles(), (QStringList{"b", "a", "d", "c", "e"}));
    QCOMPARE(f.selection(), (QList<bool>{false, true, true, false, false}));
    QCOMPARE(f.player->trackPath(0), m_files[1]); // the queue itself moved
    QVERIFY(f.model->moveSelectedTo(99));         // clamped to the end
    QCOMPARE(f.titles(), (QStringList{"b", "c", "e", "a", "d"}));
}

void TestPlaylistModel::moveSelectedIntoItselfChangesNothing() {
    Fixture f;
    QVERIFY(f.player->setQueue(urls(m_files), 0));
    f.model->click(1);
    f.model->click(3, false, true); // b c d
    QSignalSpy reordered(f.player.get(), &PlayerController::tracksReordered);
    QVERIFY(f.model->moveSelectedTo(1));
    QVERIFY(f.model->moveSelectedTo(2));
    QVERIFY(f.model->moveSelectedTo(4));
    QCOMPARE(reordered.count(), 0);
    QCOMPARE(f.titles(), (QStringList{"a", "b", "c", "d", "e"}));
}

void TestPlaylistModel::moveSelectedWithoutSelectionDoesNothing() {
    Fixture f;
    QVERIFY(f.player->setQueue(urls(m_files), 0));
    QVERIFY(!f.model->moveSelectedTo(2));
    QCOMPARE(f.titles(), (QStringList{"a", "b", "c", "d", "e"}));
}

void TestPlaylistModel::currentRowFollowsTheLoadedTrack() {
    Fixture f;
    QAbstractItemModelTester tester(f.model.get(),
                                    QAbstractItemModelTester::FailureReportingMode::QtTest);
    QVERIFY(f.player->setQueue(urls(m_files), 2));
    QCOMPARE(f.model->currentRow(), 2);
    QSignalSpy moved(f.model.get(), &PlaylistModel::currentRowChanged);
    QVERIFY(f.player->playIndex(4));
    QCOMPARE(f.model->currentRow(), 4);
    QCOMPARE(moved.count(), 1);
    QVERIFY(f.model->data(f.model->index(4), PlaylistModel::CurrentRole).toBool());
    QVERIFY(!f.model->data(f.model->index(2), PlaylistModel::CurrentRole).toBool());
    // It keeps following the track when the rows around it move.
    f.player->removeTracks({0});
    QCOMPARE(f.model->currentRow(), 3);
    f.model->click(0);
    QVERIFY(f.model->moveSelectedTo(4));
    QCOMPARE(f.model->currentRow(), 2);
    QVERIFY(f.model->data(f.model->index(2), PlaylistModel::CurrentRole).toBool());
}

void TestPlaylistModel::removingTheLoadedTrackClearsTheCurrentRow() {
    Fixture f;
    QAbstractItemModelTester tester(f.model.get(),
                                    QAbstractItemModelTester::FailureReportingMode::QtTest);
    QVERIFY(f.player->setQueue(urls(m_files), 1));
    f.model->click(1);
    f.model->removeSelected();
    QCOMPARE(f.model->currentRow(), -1);
    for (int row = 0; row < f.model->count(); ++row) {
        QVERIFY(!f.model->data(f.model->index(row), PlaylistModel::CurrentRole).toBool());
    }
    QVERIFY(f.player->hasMedia()); // it plays on
}

namespace {

/// A queue of freshly named silent files, in the given order.
QStringList namedFiles(const QTemporaryDir& dir, const QStringList& names, double seconds = 0.4) {
    QStringList paths;
    for (const QString& name : names) {
        QDir().mkpath(QFileInfo(dir.filePath(name)).absolutePath());
        paths.append(writeSilentWav(dir, name, seconds));
    }
    return paths;
}

} // namespace

void TestPlaylistModel::sortsByFileNameInNaturalCaseInsensitiveOrder() {
    QTemporaryDir dir;
    Fixture f;
    QAbstractItemModelTester tester(f.model.get(),
                                    QAbstractItemModelTester::FailureReportingMode::QtTest);
    QVERIFY(f.player->setQueue(urls(namedFiles(dir, {"t10.wav", "t2.wav", "T1.wav", "b.wav"})), 0));
    QVERIFY(f.model->sortBy(PlaylistModel::SortByFileName));
    QCOMPARE(f.titles(), (QStringList{"b", "T1", "t2", "t10"}));
}

void TestPlaylistModel::sortsByPathFolderByFolder() {
    QTemporaryDir dir;
    Fixture f;
    QVERIFY(f.player->setQueue(urls(namedFiles(dir, {"z/1.wav", "a/9.wav", "a/10.wav", "m/0.wav"})),
                               0));
    QVERIFY(f.model->sortBy(PlaylistModel::SortByPath));
    QCOMPARE(f.titles(), (QStringList{"9", "10", "0", "1"})); // a/9, a/10, m/0, z/1
}

void TestPlaylistModel::sortsByTitleFromTheTags() {
    QTemporaryDir dir;
    Fixture f;
    QStringList files = namedFiles(dir, {"zeta.wav", "Alpha.wav"});
    files.insert(1, m_tagged); // titled "Test Artist – Test Title Éloïse"
    QVERIFY(f.player->setQueue(urls(files), 0));
    QVERIFY(f.model->sortBy(PlaylistModel::SortByTitle));
    QCOMPARE(f.titles(),
             (QStringList{"Alpha", QString::fromUtf8("Test Artist – Test Title Éloïse"), "zeta"}));
}

void TestPlaylistModel::sortsByDurationWithUnknownLengthsLast() {
    QTemporaryDir dir;
    Fixture f;
    const QStringList long2 = namedFiles(dir, {"two.wav"}, 2.0);
    const QStringList short1 = namedFiles(dir, {"half.wav"}, 0.5);
    const QStringList mid = namedFiles(dir, {"one.wav"}, 1.0);
    const QString notAudio = dir.filePath("broken.mp3");
    QFile broken(notAudio);
    QVERIFY(broken.open(QIODevice::WriteOnly));
    broken.write("not audio");
    broken.close();
    QVERIFY(f.player->setQueue(urls({notAudio, long2[0], short1[0], mid[0]}), 1));
    QVERIFY(f.model->sortBy(PlaylistModel::SortByDuration));
    QCOMPARE(f.titles(), (QStringList{"half", "one", "two", "broken"}));
}

void TestPlaylistModel::sortingKeepsEqualKeysInPlaceTheSelectionAndTheLoadedTrack() {
    QTemporaryDir dir;
    Fixture f;
    QAbstractItemModelTester tester(f.model.get(),
                                    QAbstractItemModelTester::FailureReportingMode::QtTest);
    // Same length for all: sorting by duration must not move anything.
    const QStringList files = namedFiles(dir, {"c.wav", "a.wav", "b.wav"});
    QVERIFY(f.player->setQueue(urls(files), 1)); // "a" is loaded
    QVERIFY(f.model->sortBy(PlaylistModel::SortByDuration));
    QCOMPARE(f.titles(), (QStringList{"c", "a", "b"}));

    f.model->click(2); // "b" selected
    QVERIFY(f.model->sortBy(PlaylistModel::SortByFileName));
    QCOMPARE(f.titles(), (QStringList{"a", "b", "c"}));
    QCOMPARE(f.selection(), (QList<bool>{false, true, false})); // the selection moved with "b"
    QCOMPARE(f.model->currentRow(), 0);                         // and so did the loaded track
    QCOMPARE(f.player->currentIndex(), 0);
    QCOMPARE(f.player->source(), files[1]);
}

void TestPlaylistModel::sortingNeedsAtLeastTwoRows() {
    Fixture f;
    QVERIFY(!f.model->sortBy(PlaylistModel::SortByTitle));
    QVERIFY(!f.model->reverse());
    QVERIFY(!f.model->randomize());
    QVERIFY(f.player->setQueue(urls({m_files[0]}), 0));
    QVERIFY(!f.model->sortBy(PlaylistModel::SortByTitle));
    QVERIFY(!f.model->reverse());
}

void TestPlaylistModel::reverseTurnsTheListUpsideDown() {
    Fixture f;
    QAbstractItemModelTester tester(f.model.get(),
                                    QAbstractItemModelTester::FailureReportingMode::QtTest);
    QVERIFY(f.player->setQueue(urls(m_files), 2)); // "c" is loaded
    QVERIFY(f.model->reverse());
    QCOMPARE(f.titles(), (QStringList{"e", "d", "c", "b", "a"}));
    QCOMPARE(f.player->source(), m_files[2]);
    QVERIFY(f.model->reverse());
    QCOMPARE(f.titles(), (QStringList{"a", "b", "c", "d", "e"}));
}

void TestPlaylistModel::randomizeKeepsEveryTrackOnce() {
    QTemporaryDir dir;
    Fixture f;
    QAbstractItemModelTester tester(f.model.get(),
                                    QAbstractItemModelTester::FailureReportingMode::QtTest);
    QStringList names;
    for (int i = 0; i < 24; ++i) {
        names.append(QString("%1.wav").arg(i + 100));
    }
    const QStringList files = namedFiles(dir, names, 0.05);
    QVERIFY(f.player->setQueue(urls(files), 5));
    const QString loaded = f.player->source();
    QVERIFY(f.model->randomize());
    QStringList after = f.player->trackPaths();
    QVERIFY(after != files); // 1 chance in 24! that a random order is the same one
    after.sort();
    QCOMPARE(after, files);
    QCOMPARE(f.player->source(), loaded);
    QCOMPARE(f.player->trackPath(f.player->currentIndex()), loaded);
}

void TestPlaylistModel::totalTimeIsReadInTheBackgroundAndFollowsEdits() {
    QTemporaryDir dir;
    Fixture f;
    QSignalSpy changes(f.model.get(), &PlaylistModel::totalChanged);
    QCOMPARE(f.model->totalSeconds(), 0.0);
    QVERIFY(f.model->totalComplete()); // nothing to read

    const QStringList files = namedFiles(dir, {"a.wav", "b.wav", "c.wav", "d.wav"}, 0.5);
    QVERIFY(f.player->setQueue(urls(files), 0));
    QVERIFY(!f.model->totalComplete()); // the list was just replaced: nobody has read the tags yet
    QTRY_VERIFY(f.model->totalComplete());
    QVERIFY(qAbs(f.model->totalSeconds() - 2.0) < 0.05);
    QVERIFY(changes.count() >= 2);

    f.player->removeTracks({0, 1});
    QVERIFY(f.model->totalComplete());
    QVERIFY(qAbs(f.model->totalSeconds() - 1.0) < 0.05);

    f.player->enqueue(urls(namedFiles(dir, {"e.wav"}, 3.0)));
    QVERIFY(!f.model->totalComplete());
    QTRY_VERIFY(f.model->totalComplete());
    QVERIFY(qAbs(f.model->totalSeconds() - 4.0) < 0.05);

    // Reordering changes nothing; a new list starts over.
    QVERIFY(f.model->reverse());
    QVERIFY(qAbs(f.model->totalSeconds() - 4.0) < 0.05);
    QVERIFY(f.player->setQueue(urls({files[0]}), 0));
    QTRY_VERIFY(f.model->totalComplete());
    QVERIFY(qAbs(f.model->totalSeconds() - 0.5) < 0.05);
}

void TestPlaylistModel::saveWritesTitlesAndLengthsAndReadsBack() {
    QTemporaryDir dir;
    Fixture f;
    const QStringList files = namedFiles(dir, {"one.wav", "two.wav"}, 1.0);
    QVERIFY(f.player->setQueue(urls({files[1], m_tagged, files[0]}), 0));
    const QString list = dir.filePath("out.m3u8");
    QVERIFY(f.model->save(QUrl::fromLocalFile(list)));

    QFile file(list);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(file.readAll());
    QVERIFY(text.startsWith("#EXTM3U\n#EXTINF:1,two\ntwo.wav\n"));
    QVERIFY(text.contains(QString::fromUtf8("Test Artist – Test Title Éloïse\n")));
    QCOMPARE(pulse::playlist::readPlaylist(list).files,
             (QStringList{files[1], m_tagged, files[0]}));
    QVERIFY(!f.model->save(QUrl::fromLocalFile(dir.filePath("no/dir/x.m3u8"))));
}

QTEST_MAIN(TestPlaylistModel)
#include "test_playlistmodel.moc"
