#include "playback/PlayQueue.h"

#include <QtTest>

#include <algorithm>
#include <optional>
#include <set>
#include <vector>

using pulse::playback::Advance;
using pulse::playback::PlayQueue;
using pulse::playback::RepeatMode;

namespace {

/// Plays the whole queue to its natural end and returns the order followed.
std::vector<std::size_t> playThrough(PlayQueue& queue, std::size_t limit = 1000) {
    std::vector<std::size_t> played;
    auto track = queue.start();
    while (track && played.size() < limit) {
        played.push_back(*track);
        track = queue.next(Advance::Natural);
    }
    return played;
}

std::vector<std::size_t> range(std::size_t n) {
    std::vector<std::size_t> v(n);
    for (std::size_t i = 0; i < n; ++i) {
        v[i] = i;
    }
    return v;
}

} // namespace

class TestPlayQueue : public QObject {
    Q_OBJECT

private slots:
    void emptyQueueGoesNowhere();
    void startsAtTheFirstTrack();
    void sequentialPlaybackStopsAtTheEnd();
    void repeatAllWraps();
    void repeatOneReplaysOnlyOnNaturalEnd();
    void manualNextAtTheEndOfTheListStays();
    void previousWalksBack();
    void previousWrapsOnlyWithRepeatAll();
    void selectJumpsAndContinuesFromThere();
    void peekNeverMoves();
    void shuffleVisitsEveryTrackOnce();
    void shuffleIsReproducibleWithASeed();
    void shuffleActuallyShuffles();
    void shuffleWithRepeatAllStartsFreshCyclesWithoutImmediateRepeat();
    void peekAgreesWithNextAcrossAShuffledWrap();
    void shufflePreviousReturnsToThePlayedTracks();
    void togglingShuffleKeepsTheCurrentTrack();
    void selectWhileShufflingKeepsTheTrackFirstAndTheRestAvailable();
    void advanceToKeepsTheHistoryWhenShuffling();
    void advanceToJustMovesWhenNotShuffling();
    void appendJoinsTheUnplayedPart();
    void appendWhileShufflingNeverRepeatsOrLosesTracks();
    void resetForgetsTheCurrentTrack();
    void copyIsAnIndependentSnapshot();
    void removeRenumbersAndKeepsTheCurrentTrack();
    void removingTheCurrentTrackLeavesAGapThatNextAndPreviousStepOver();
    void removingTheLastCurrentTrackWrapsOnlyWithRepeatAll();
    void removeIgnoresWhatIsNotATrack();
    void removingEverythingEmptiesTheQueue();
    void removeWhileShufflingKeepsEveryRemainingTrackOnce();
    void removingTheCurrentTrackWhileShufflingContinuesTheCycle();
    void reorderRelabelsAndKeepsTheCurrentTrack();
    void reorderKeepsTheShuffledOrder();
    void reorderRefusesWhatIsNotAPermutation();
    void reorderAfterRemovingTheCurrentTrackKeepsTheGap();
};

void TestPlayQueue::emptyQueueGoesNowhere() {
    PlayQueue queue(1);
    QVERIFY(!queue.current());
    QVERIFY(!queue.start());
    QVERIFY(!queue.peekNext(Advance::Natural));
    QVERIFY(!queue.next(Advance::Manual));
    QVERIFY(!queue.previous());
    queue.setRepeat(RepeatMode::All);
    queue.setShuffle(true);
    QVERIFY(!queue.next(Advance::Natural));
    queue.select(3); // out of range: ignored
    QVERIFY(!queue.current());
}

void TestPlayQueue::startsAtTheFirstTrack() {
    PlayQueue queue(1);
    queue.reset(4);
    QVERIFY(!queue.current()); // nothing selected yet
    QCOMPARE(queue.peekNext(Advance::Natural), std::optional<std::size_t>(0));
    QCOMPARE(queue.start(), std::optional<std::size_t>(0));
    QCOMPARE(queue.current(), std::optional<std::size_t>(0));
}

void TestPlayQueue::sequentialPlaybackStopsAtTheEnd() {
    PlayQueue queue(1);
    queue.reset(4);
    QCOMPARE(playThrough(queue), range(4));
    QCOMPARE(queue.current(), std::optional<std::size_t>(3)); // stays on the last one
    QVERIFY(!queue.next(Advance::Natural));
}

void TestPlayQueue::repeatAllWraps() {
    PlayQueue queue(1);
    queue.reset(3);
    queue.setRepeat(RepeatMode::All);
    const auto played = playThrough(queue, 8);
    QCOMPARE(played, (std::vector<std::size_t>{0, 1, 2, 0, 1, 2, 0, 1}));
}

void TestPlayQueue::repeatOneReplaysOnlyOnNaturalEnd() {
    PlayQueue queue(1);
    queue.reset(3);
    queue.setRepeat(RepeatMode::One);
    queue.select(1);
    QCOMPARE(queue.next(Advance::Natural), std::optional<std::size_t>(1));
    QCOMPARE(queue.next(Advance::Natural), std::optional<std::size_t>(1));
    QCOMPARE(queue.next(Advance::Manual), std::optional<std::size_t>(2)); // the user moves on
    QCOMPARE(queue.current(), std::optional<std::size_t>(2));
    QVERIFY(!queue.next(Advance::Manual)); // end of the list: repeat-one does not wrap
}

void TestPlayQueue::manualNextAtTheEndOfTheListStays() {
    PlayQueue queue(1);
    queue.reset(2);
    queue.select(1);
    QVERIFY(!queue.next(Advance::Manual));
    QCOMPARE(queue.current(), std::optional<std::size_t>(1));
}

void TestPlayQueue::previousWalksBack() {
    PlayQueue queue(1);
    queue.reset(3);
    queue.select(2);
    QCOMPARE(queue.previous(), std::optional<std::size_t>(1));
    QCOMPARE(queue.previous(), std::optional<std::size_t>(0));
    QVERIFY(!queue.previous());
    QCOMPARE(queue.current(), std::optional<std::size_t>(0));
}

void TestPlayQueue::previousWrapsOnlyWithRepeatAll() {
    PlayQueue queue(1);
    queue.reset(3);
    queue.select(0);
    QVERIFY(!queue.peekPrevious());
    queue.setRepeat(RepeatMode::One);
    QVERIFY(!queue.peekPrevious());
    queue.setRepeat(RepeatMode::All);
    QCOMPARE(queue.previous(), std::optional<std::size_t>(2));
    QCOMPARE(queue.current(), std::optional<std::size_t>(2));
}

void TestPlayQueue::selectJumpsAndContinuesFromThere() {
    PlayQueue queue(1);
    queue.reset(5);
    queue.select(2);
    QCOMPARE(queue.current(), std::optional<std::size_t>(2));
    QCOMPARE(queue.next(Advance::Natural), std::optional<std::size_t>(3));
}

void TestPlayQueue::peekNeverMoves() {
    PlayQueue queue(7);
    queue.reset(5);
    queue.setShuffle(true);
    queue.setRepeat(RepeatMode::All);
    queue.start();
    const auto before = queue.current();
    for (int i = 0; i < 3; ++i) {
        (void)queue.peekNext(Advance::Natural);
        (void)queue.peekPrevious();
    }
    QCOMPARE(queue.current(), before);
}

void TestPlayQueue::shuffleVisitsEveryTrackOnce() {
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        PlayQueue queue(seed);
        queue.reset(12);
        queue.setShuffle(true);
        auto played = playThrough(queue);
        QCOMPARE(played.size(), std::size_t{12});
        std::sort(played.begin(), played.end());
        QCOMPARE(played, range(12));
    }
}

void TestPlayQueue::shuffleIsReproducibleWithASeed() {
    PlayQueue a(42);
    PlayQueue b(42);
    for (PlayQueue* q : {&a, &b}) {
        q->reset(10);
        q->setShuffle(true);
    }
    QCOMPARE(playThrough(a), playThrough(b));
}

void TestPlayQueue::shuffleActuallyShuffles() {
    PlayQueue queue(5);
    queue.reset(30);
    queue.setShuffle(true);
    QVERIFY(playThrough(queue) != range(30)); // 1 chance in 30! of a false alarm
}

void TestPlayQueue::shuffleWithRepeatAllStartsFreshCyclesWithoutImmediateRepeat() {
    for (std::uint32_t seed = 1; seed <= 30; ++seed) {
        PlayQueue queue(seed);
        queue.reset(4);
        queue.setShuffle(true);
        queue.setRepeat(RepeatMode::All);
        const auto played = playThrough(queue, 40);
        QCOMPARE(played.size(), std::size_t{40});
        for (std::size_t cycle = 0; cycle < 10; ++cycle) {
            std::set<std::size_t> seen(played.begin() + static_cast<std::ptrdiff_t>(cycle * 4),
                                       played.begin() + static_cast<std::ptrdiff_t>(cycle * 4 + 4));
            QCOMPARE(seen.size(), std::size_t{4}); // each cycle is a full permutation
            if (cycle > 0) {
                QVERIFY(played[cycle * 4] != played[cycle * 4 - 1]); // no back-to-back repeat
            }
        }
    }
}

void TestPlayQueue::peekAgreesWithNextAcrossAShuffledWrap() {
    for (std::uint32_t seed = 1; seed <= 30; ++seed) {
        PlayQueue queue(seed);
        queue.reset(3);
        queue.setShuffle(true);
        queue.setRepeat(RepeatMode::All);
        queue.start();
        for (int step = 0; step < 12; ++step) {
            const auto peeked = queue.peekNext(Advance::Natural);
            QCOMPARE(queue.next(Advance::Natural), peeked);
        }
    }
}

void TestPlayQueue::shufflePreviousReturnsToThePlayedTracks() {
    PlayQueue queue(3);
    queue.reset(6);
    queue.setShuffle(true);
    const auto first = queue.start();
    const auto second = queue.next(Advance::Natural);
    const auto third = queue.next(Advance::Natural);
    QCOMPARE(queue.previous(), second);
    QCOMPARE(queue.previous(), first);
    QVERIFY(!queue.previous());
    QCOMPARE(queue.next(Advance::Natural), second); // and forward again along the same order
    QCOMPARE(queue.next(Advance::Natural), third);
}

void TestPlayQueue::togglingShuffleKeepsTheCurrentTrack() {
    PlayQueue queue(9);
    queue.reset(8);
    queue.select(5);
    queue.setShuffle(true);
    QCOMPARE(queue.current(), std::optional<std::size_t>(5));
    // Everything else is still to come, exactly once.
    std::set<std::size_t> rest;
    while (auto t = queue.next(Advance::Natural)) {
        rest.insert(*t);
    }
    QCOMPARE(rest.size(), std::size_t{7});
    QVERIFY(!rest.contains(5));

    const auto here = queue.current(); // wherever the shuffled walk ended
    queue.setShuffle(false);
    QCOMPARE(queue.current(), here); // turning shuffle off keeps the track...
    QCOMPARE(queue.previous(), here && *here > 0 ? std::optional<std::size_t>(*here - 1)
                                                 : std::optional<std::size_t>());
    // ...and the order becomes the list order again.
}

void TestPlayQueue::selectWhileShufflingKeepsTheTrackFirstAndTheRestAvailable() {
    PlayQueue queue(11);
    queue.reset(6);
    queue.setShuffle(true);
    queue.start();
    queue.select(4);
    QCOMPARE(queue.current(), std::optional<std::size_t>(4));
    std::set<std::size_t> rest;
    while (auto t = queue.next(Advance::Natural)) {
        rest.insert(*t);
    }
    QCOMPARE(rest.size(), std::size_t{5});
    QVERIFY(!rest.contains(4));
}

void TestPlayQueue::advanceToKeepsTheHistoryWhenShuffling() {
    for (std::uint32_t seed = 1; seed <= 30; ++seed) {
        PlayQueue queue(seed);
        queue.reset(8);
        queue.setShuffle(true);
        std::vector<std::size_t> played;
        played.push_back(*queue.start());
        played.push_back(*queue.next(Advance::Natural));
        played.push_back(*queue.next(Advance::Natural));

        // The caller commits to a track that is not the one planned next (it may even be a
        // track that was already played).
        const std::size_t forced = seed % 8;
        queue.advanceTo(forced);
        QCOMPARE(queue.current(), std::optional<std::size_t>(forced));
        if (std::find(played.begin(), played.end(), forced) == played.end()) {
            played.push_back(forced);
        } else {
            played.push_back(forced); // a repeat: allowed, it was forced
        }
        while (auto t = queue.next(Advance::Natural)) {
            played.push_back(*t);
        }
        // Everything was played at least once, and nothing but the forced track more than once.
        std::vector<std::size_t> sorted = played;
        std::sort(sorted.begin(), sorted.end());
        sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
        QCOMPARE(sorted, range(8));
        QVERIFY(played.size() <= 9);
        // And "previous" still walks back through the history.
        QCOMPARE(queue.previous().has_value(), true);
    }
}

void TestPlayQueue::advanceToJustMovesWhenNotShuffling() {
    PlayQueue queue(1);
    queue.reset(5);
    queue.select(1);
    queue.advanceTo(3);
    QCOMPARE(queue.current(), std::optional<std::size_t>(3));
    QCOMPARE(queue.next(Advance::Natural), std::optional<std::size_t>(4));
    queue.advanceTo(9); // out of range: ignored
    QCOMPARE(queue.current(), std::optional<std::size_t>(4));
}

void TestPlayQueue::appendJoinsTheUnplayedPart() {
    PlayQueue queue(1);
    queue.reset(2);
    queue.select(1);
    queue.append(2);
    QCOMPARE(queue.size(), std::size_t{4});
    QCOMPARE(queue.next(Advance::Natural), std::optional<std::size_t>(2));
    QCOMPARE(queue.next(Advance::Natural), std::optional<std::size_t>(3));
    QVERIFY(!queue.next(Advance::Natural));
}

void TestPlayQueue::appendWhileShufflingNeverRepeatsOrLosesTracks() {
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        PlayQueue queue(seed);
        queue.reset(5);
        queue.setShuffle(true);
        std::vector<std::size_t> played;
        played.push_back(*queue.start());
        played.push_back(*queue.next(Advance::Natural));
        queue.append(4);
        while (auto t = queue.next(Advance::Natural)) {
            played.push_back(*t);
        }
        QCOMPARE(played.size(), std::size_t{9});
        std::sort(played.begin(), played.end());
        QCOMPARE(played, range(9));
    }
}

void TestPlayQueue::resetForgetsTheCurrentTrack() {
    PlayQueue queue(1);
    queue.reset(3);
    queue.select(2);
    queue.reset(3);
    QVERIFY(!queue.current());
    QCOMPARE(queue.size(), std::size_t{3});
}

void TestPlayQueue::copyIsAnIndependentSnapshot() {
    PlayQueue queue(1);
    queue.reset(4);
    queue.select(1);
    const PlayQueue snapshot = queue;
    queue.next(Advance::Natural);
    queue.setRepeat(RepeatMode::All);
    QCOMPARE(snapshot.current(), std::optional<std::size_t>(1));
    QCOMPARE(snapshot.repeat(), RepeatMode::Off);
    queue = snapshot; // undo
    QCOMPARE(queue.current(), std::optional<std::size_t>(1));
}

void TestPlayQueue::removeRenumbersAndKeepsTheCurrentTrack() {
    PlayQueue queue(1);
    queue.reset(5);
    queue.select(3);
    QVERIFY(!queue.remove({0, 1}));
    QCOMPARE(queue.size(), std::size_t{3});
    QCOMPARE(queue.current(), std::optional<std::size_t>(1)); // was 3
    QVERIFY(!queue.currentRemoved());
    QCOMPARE(queue.peekNext(Advance::Natural), std::optional<std::size_t>(2));
    QCOMPARE(queue.peekPrevious(), std::optional<std::size_t>(0));
    QVERIFY(!queue.remove({2})); // a track after the current one: nothing moves
    QCOMPARE(queue.current(), std::optional<std::size_t>(1));
    QVERIFY(!queue.peekNext(Advance::Natural));
}

void TestPlayQueue::removingTheCurrentTrackLeavesAGapThatNextAndPreviousStepOver() {
    PlayQueue queue(1);
    queue.reset(5);
    queue.select(2);
    QVERIFY(queue.remove({2}));
    QVERIFY(queue.currentRemoved());
    QVERIFY(!queue.current());
    QCOMPARE(queue.size(), std::size_t{4});
    // The track that followed (old 3) is now 2; the one before stays 1.
    QCOMPARE(queue.peekNext(Advance::Natural), std::optional<std::size_t>(2));
    QCOMPARE(queue.peekNext(Advance::Manual), std::optional<std::size_t>(2));
    QCOMPARE(queue.peekPrevious(), std::optional<std::size_t>(1));

    PlayQueue forward = queue;
    QCOMPARE(forward.next(Advance::Natural), std::optional<std::size_t>(2));
    QCOMPARE(forward.current(), std::optional<std::size_t>(2));
    QVERIFY(!forward.currentRemoved());
    QCOMPARE(forward.next(Advance::Natural), std::optional<std::size_t>(3));

    PlayQueue backward = queue;
    QCOMPARE(backward.previous(), std::optional<std::size_t>(1));
    QCOMPARE(backward.current(), std::optional<std::size_t>(1));
    QCOMPARE(backward.next(Advance::Natural), std::optional<std::size_t>(2));

    // Repeat-one does not replay a track that is gone.
    queue.setRepeat(RepeatMode::One);
    QCOMPARE(queue.peekNext(Advance::Natural), std::optional<std::size_t>(2));
}

void TestPlayQueue::removingTheLastCurrentTrackWrapsOnlyWithRepeatAll() {
    PlayQueue queue(1);
    queue.reset(5);
    queue.select(4);
    QVERIFY(queue.remove({4}));
    QVERIFY(!queue.peekNext(Advance::Natural)); // nothing after it
    QCOMPARE(queue.peekPrevious(), std::optional<std::size_t>(3));
    queue.setRepeat(RepeatMode::All);
    QCOMPARE(queue.peekNext(Advance::Natural), std::optional<std::size_t>(0));
    QCOMPARE(queue.next(Advance::Natural), std::optional<std::size_t>(0));
    QCOMPARE(queue.current(), std::optional<std::size_t>(0));

    // The first track removed: nothing before it, "previous" wraps only with repeat-all.
    PlayQueue first(1);
    first.reset(3);
    first.select(0);
    QVERIFY(first.remove({0}));
    QVERIFY(!first.peekPrevious());
    QCOMPARE(first.peekNext(Advance::Natural), std::optional<std::size_t>(0));
    first.setRepeat(RepeatMode::All);
    QCOMPARE(first.peekPrevious(), std::optional<std::size_t>(1));
}

void TestPlayQueue::removeIgnoresWhatIsNotATrack() {
    PlayQueue queue(1);
    queue.reset(3);
    queue.select(1);
    QVERIFY(!queue.remove({}));
    QVERIFY(!queue.remove({7}));
    QCOMPARE(queue.size(), std::size_t{3});
    QCOMPARE(queue.current(), std::optional<std::size_t>(1));
    QVERIFY(!queue.remove({2, 2, 9})); // a duplicate counts once, the stranger not at all
    QCOMPARE(queue.size(), std::size_t{2});
}

void TestPlayQueue::removingEverythingEmptiesTheQueue() {
    PlayQueue queue(1);
    queue.reset(3);
    queue.select(1);
    QVERIFY(queue.remove({0, 1, 2}));
    QCOMPARE(queue.size(), std::size_t{0});
    QVERIFY(!queue.current());
    QVERIFY(!queue.currentRemoved());
    QVERIFY(!queue.peekNext(Advance::Manual));
    QVERIFY(!queue.start());
    queue.append(2); // and it can be refilled
    QCOMPARE(queue.start(), std::optional<std::size_t>(0));
}

void TestPlayQueue::removeWhileShufflingKeepsEveryRemainingTrackOnce() {
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        PlayQueue queue(seed);
        queue.reset(8);
        queue.setShuffle(true);
        queue.start();
        queue.next(Advance::Natural);
        // Three tracks other than the current one (which may be any of 0..7).
        std::vector<std::size_t> doomed;
        for (std::size_t index = 1; index < 8 && doomed.size() < 3; index += 2) {
            if (index != *queue.current()) {
                doomed.push_back(index);
            }
        }
        QCOMPARE(doomed.size(), std::size_t{3});
        QVERIFY(!queue.remove(doomed));
        QCOMPARE(queue.size(), std::size_t{5});
        QVERIFY(queue.current());
        QVERIFY(*queue.current() < 5);
        // Walk back to the start of the cycle, then forward to its end: all five, each once.
        while (queue.previous()) {
        }
        std::multiset<std::size_t> seen;
        seen.insert(*queue.current());
        while (auto next = queue.next(Advance::Natural)) {
            seen.insert(*next);
        }
        QCOMPARE(seen.size(), std::size_t{5});
        QCOMPARE(std::set<std::size_t>(seen.begin(), seen.end()).size(), std::size_t{5});
        QVERIFY(*seen.rbegin() < 5);
    }
}

void TestPlayQueue::removingTheCurrentTrackWhileShufflingContinuesTheCycle() {
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        PlayQueue queue(seed);
        queue.reset(6);
        queue.setShuffle(true);
        queue.start();
        const auto second = queue.next(Advance::Natural); // two tracks played, this one is current
        QVERIFY(second);
        QVERIFY(queue.remove({*second}));
        QVERIFY(!queue.current());
        // The rest of the cycle: the 3 tracks never played (4 remain besides the one played first).
        std::set<std::size_t> rest;
        while (auto next = queue.next(Advance::Natural)) {
            rest.insert(*next);
        }
        QCOMPARE(rest.size(), std::size_t{4});
    }
}

void TestPlayQueue::reorderRelabelsAndKeepsTheCurrentTrack() {
    PlayQueue queue(1);
    queue.reset(4);
    queue.select(1);
    QVERIFY(queue.reorder({1, 0, 2, 3})); // old track 1 goes to the front
    QCOMPARE(queue.current(), std::optional<std::size_t>(0));
    QCOMPARE(queue.peekNext(Advance::Natural), std::optional<std::size_t>(1)); // the old track 0
    QVERIFY(queue.reorder({3, 2, 1, 0}));                                      // reverse
    QCOMPARE(queue.current(), std::optional<std::size_t>(3));
    QVERIFY(!queue.peekNext(Advance::Natural));
    QCOMPARE(queue.peekPrevious(), std::optional<std::size_t>(2));
}

void TestPlayQueue::reorderKeepsTheShuffledOrder() {
    // Two identical queues: one plays the list as it was, the other after a rearrangement. They
    // must visit the same tracks in the same order, only under other numbers.
    const std::vector<std::size_t> permutation = {3, 0, 4, 1, 2}; // new position -> old index
    std::vector<std::size_t> newNumber(5);
    for (std::size_t position = 0; position < permutation.size(); ++position) {
        newNumber[permutation[position]] = position;
    }
    PlayQueue plain(7);
    PlayQueue moved(7);
    for (PlayQueue* queue : {&plain, &moved}) {
        queue->reset(5);
        queue->setShuffle(true);
        queue->start();
        queue->next(Advance::Natural);
    }
    QVERIFY(moved.reorder(permutation));
    QCOMPARE(moved.current(), std::optional<std::size_t>(newNumber[*plain.current()]));
    while (true) {
        const auto before = plain.next(Advance::Natural);
        const auto after = moved.next(Advance::Natural);
        QCOMPARE(after.has_value(), before.has_value());
        if (!before) {
            break;
        }
        QCOMPARE(*after, newNumber[*before]);
    }
}

void TestPlayQueue::reorderRefusesWhatIsNotAPermutation() {
    PlayQueue queue(1);
    queue.reset(3);
    queue.select(1);
    QVERIFY(!queue.reorder({0, 1}));                          // too short
    QVERIFY(!queue.reorder({0, 1, 1}));                       // repeated
    QVERIFY(!queue.reorder({0, 1, 3}));                       // out of range
    QCOMPARE(queue.current(), std::optional<std::size_t>(1)); // untouched
    QVERIFY(queue.reorder({0, 1, 2}));
    QCOMPARE(queue.current(), std::optional<std::size_t>(1));
}

void TestPlayQueue::reorderAfterRemovingTheCurrentTrackKeepsTheGap() {
    PlayQueue queue(1);
    queue.reset(4);
    queue.select(1);
    QVERIFY(queue.remove({1}));        // [a c d] with the gap before c
    QVERIFY(queue.reorder({2, 0, 1})); // d a c
    QVERIFY(queue.currentRemoved());
    QVERIFY(!queue.current());
    // The gap stays in front of the track that followed it (c, now at 2).
    QCOMPARE(queue.peekNext(Advance::Natural), std::optional<std::size_t>(2));
    QCOMPARE(queue.next(Advance::Natural), std::optional<std::size_t>(2));
}

QTEST_APPLESS_MAIN(TestPlayQueue)
#include "test_playqueue.moc"
