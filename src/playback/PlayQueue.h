#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

namespace pulse::playback {

enum class RepeatMode {
    Off, ///< stop after the last track
    All, ///< wrap around to the first track
    One, ///< replay the current track when it ends naturally
};

/// How the move to the next track was triggered. They differ only with `RepeatMode::One`: a track
/// that ends by itself is replayed, whereas the user pressing "next" moves on.
enum class Advance { Natural, Manual };

/// Playing order over a list of tracks, identified by their index in that list (the list itself,
/// with paths and tags, belongs to the caller — the playlist from step 5 will own it).
///
/// With shuffle on, the order is a random permutation in which every track appears once per cycle;
/// "previous" walks back through it. The class is cheap to copy, so callers can snapshot it to
/// undo a move whose track turned out to be unplayable. Not thread-safe.
class PlayQueue {
public:
    /// @p seed makes the shuffle reproducible (tests); the default seeds from the system.
    explicit PlayQueue(std::uint32_t seed = std::random_device{}());

    [[nodiscard]] std::size_t size() const { return m_size; }
    /// Index of the current track, or nullopt before the first `select` / `start` and when empty.
    [[nodiscard]] std::optional<std::size_t> current() const;
    /// True after `remove` took the current track out (see there).
    [[nodiscard]] bool currentRemoved() const { return m_gone; }

    /// Replaces the list by @p count new tracks; nothing is current afterwards.
    void reset(std::size_t count);
    /// Adds @p count tracks at the end of the list. With shuffle on they are mixed into the part of
    /// the order that has not been played yet.
    void append(std::size_t count);

    /// Removes the tracks at @p indices (ascending, unique, in range; anything else is ignored) and
    /// renumbers those after them. Returns true when the current track was among them: it is then
    /// *gone* — `current()` is empty — but the queue remembers where it was, so `next` continues
    /// with the track that followed it and `previous` with the one before (the caller may well keep
    /// playing the removed track until it ends). A new `select` / `start` / `reset` ends that
    /// state.
    bool remove(const std::vector<std::size_t>& indices);
    /// Renumbers the tracks after the list was rearranged: @p permutation holds, for every new
    /// position, the old index of the track now there (so it must be a permutation of 0..size-1,
    /// otherwise nothing happens and false is returned). The playing order — what comes after what
    /// when shuffling — and the current track are kept, only relabelled.
    bool reorder(const std::vector<std::size_t>& permutation);

    /// Makes @p index current (ignored when out of range). With shuffle on, the remaining tracks
    /// are reshuffled after it and the "previous" history is dropped.
    void select(std::size_t index);
    /// Makes @p index current like `next` would have, but for a track the caller is already
    /// committed to: with shuffle on, it is pulled out of the order and placed right after the
    /// current position, so the tracks already played are kept (unlike `select`, which starts a
    /// new cycle) and the others still come afterwards.
    void advanceTo(std::size_t index);
    /// Makes the first track of the playing order current (a random one when shuffling).
    std::optional<std::size_t> start();

    void setShuffle(bool enabled);
    void setRepeat(RepeatMode mode);
    [[nodiscard]] bool shuffle() const { return m_shuffle; }
    [[nodiscard]] RepeatMode repeat() const { return m_repeat; }

    /// The track that @p how would lead to, without moving; nullopt when playback should end.
    /// With nothing current yet, this is the first track of the order.
    [[nodiscard]] std::optional<std::size_t> peekNext(Advance how) const;
    /// Moves to that track and returns it. Calling `peekNext` first never changes the outcome.
    std::optional<std::size_t> next(Advance how);

    /// The track before the current one in the playing order; nullopt at its start (or wraps to
    /// the last one with `RepeatMode::All`).
    [[nodiscard]] std::optional<std::size_t> peekPrevious() const;
    std::optional<std::size_t> previous();

private:
    void rebuildOrder(std::optional<std::size_t> first);
    [[nodiscard]] std::vector<std::size_t> freshOrder(std::optional<std::size_t> avoidFirst) const;

    std::size_t m_size = 0;
    bool m_shuffle = false;
    RepeatMode m_repeat = RepeatMode::Off;
    std::vector<std::size_t> m_order;    ///< playing order: a permutation of 0..m_size-1
    std::optional<std::size_t> m_cursor; ///< position of the current track within m_order
    /// The current track was removed: `m_cursor` then is the position of the track that slid into
    /// its place (== size when it was the last), and "previous" starts at `m_cursor - 1`.
    bool m_gone = false;
    /// The order the next cycle will follow with shuffle + repeat-all, decided as soon as someone
    /// asks (so that peeking and moving agree). Cleared by every change of list or mode.
    mutable std::vector<std::size_t> m_nextCycle;
    mutable std::mt19937 m_random;
};

} // namespace pulse::playback
