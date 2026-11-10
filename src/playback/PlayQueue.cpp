#include "playback/PlayQueue.h"

#include <algorithm>
#include <numeric>
#include <utility>

namespace pulse::playback {

PlayQueue::PlayQueue(std::uint32_t seed) : m_random(seed) {}

std::optional<std::size_t> PlayQueue::current() const {
    if (!m_cursor || m_gone) {
        return std::nullopt;
    }
    return m_order[*m_cursor];
}

std::vector<std::size_t> PlayQueue::freshOrder(std::optional<std::size_t> avoidFirst) const {
    std::vector<std::size_t> order(m_size);
    std::iota(order.begin(), order.end(), std::size_t{0});
    if (!m_shuffle) {
        return order;
    }
    std::shuffle(order.begin(), order.end(), m_random);
    if (avoidFirst && order.size() > 1 && order.front() == *avoidFirst) {
        // Do not open a new cycle with the track that just closed the previous one.
        std::uniform_int_distribution<std::size_t> pick(1, order.size() - 1);
        std::swap(order.front(), order[pick(m_random)]);
    }
    return order;
}

void PlayQueue::rebuildOrder(std::optional<std::size_t> first) {
    m_nextCycle.clear();
    m_gone = false;
    m_order = freshOrder(std::nullopt);
    if (first) {
        // Put the requested track in front (a permutation keeps every track exactly once).
        const auto where = std::find(m_order.begin(), m_order.end(), *first);
        std::iter_swap(m_order.begin(), where);
        m_cursor = 0;
    } else {
        m_cursor.reset();
    }
}

void PlayQueue::reset(std::size_t count) {
    m_size = count;
    rebuildOrder(std::nullopt);
}

void PlayQueue::append(std::size_t count) {
    m_nextCycle.clear();
    const std::size_t firstNew = m_size;
    m_size += count;
    if (!m_shuffle) {
        m_order.resize(m_size);
        std::iota(m_order.begin() + static_cast<std::ptrdiff_t>(firstNew), m_order.end(), firstNew);
        return;
    }
    // Mix the new tracks into what has not been played yet; the history stays untouched.
    const std::size_t lowest = m_cursor ? (m_gone ? *m_cursor : *m_cursor + 1) : 0;
    for (std::size_t index = firstNew; index < m_size; ++index) {
        std::uniform_int_distribution<std::size_t> pick(lowest, m_order.size());
        m_order.insert(m_order.begin() + static_cast<std::ptrdiff_t>(pick(m_random)), index);
    }
}

void PlayQueue::select(std::size_t index) {
    if (index >= m_size) {
        return;
    }
    m_nextCycle.clear();
    m_gone = false;
    if (m_shuffle) {
        rebuildOrder(index);
    } else {
        m_cursor = index; // the order is the identity
    }
}

void PlayQueue::advanceTo(std::size_t index) {
    if (index >= m_size) {
        return;
    }
    m_nextCycle.clear();
    if (!m_shuffle) {
        m_cursor = index; // the order is the identity
        m_gone = false;
        return;
    }
    const auto where = std::find(m_order.begin(), m_order.end(), index);
    const auto position = static_cast<std::size_t>(where - m_order.begin());
    // Entries up to and including the current one count as played. Pull the track out of the
    // order and put it back at the end of that played part: it becomes the current entry, and
    // nothing else changes side.
    const std::size_t playedCount = m_cursor ? (m_gone ? *m_cursor : *m_cursor + 1) : 0;
    m_gone = false;
    m_order.erase(where);
    const std::size_t insertAt = position < playedCount ? playedCount - 1 : playedCount;
    m_order.insert(m_order.begin() + static_cast<std::ptrdiff_t>(insertAt), index);
    m_cursor = insertAt;
}

bool PlayQueue::remove(const std::vector<std::size_t>& indices) {
    std::vector<char> dropped(m_size, 0);
    std::size_t droppedCount = 0;
    for (const std::size_t index : indices) {
        if (index < m_size && dropped[index] == 0) {
            dropped[index] = 1;
            ++droppedCount;
        }
    }
    if (droppedCount == 0) {
        return false;
    }
    m_nextCycle.clear();

    // New number of every surviving track (the count of survivors before it).
    std::vector<std::size_t> renumbered(m_size, 0);
    std::size_t kept = 0;
    for (std::size_t index = 0; index < m_size; ++index) {
        renumbered[index] = kept;
        kept += dropped[index] == 0 ? 1 : 0;
    }

    std::vector<std::size_t> order;
    order.reserve(kept);
    std::size_t keptBeforeCursor = 0;
    bool removedCurrent = false;
    for (std::size_t position = 0; position < m_order.size(); ++position) {
        const bool atCursor = m_cursor && position == *m_cursor;
        if (dropped[m_order[position]] != 0) {
            removedCurrent = removedCurrent || (atCursor && !m_gone);
            continue;
        }
        if (m_cursor && position < *m_cursor) {
            ++keptBeforeCursor;
        }
        order.push_back(renumbered[m_order[position]]);
    }
    m_size = kept;
    m_order = std::move(order);
    if (m_size == 0 || !m_cursor) {
        m_cursor.reset();
        m_gone = false;
        return removedCurrent;
    }
    m_cursor = keptBeforeCursor; // the current track's place, or that of the one that followed it
    m_gone = m_gone || removedCurrent;
    return removedCurrent;
}

bool PlayQueue::reorder(const std::vector<std::size_t>& permutation) {
    if (permutation.size() != m_size) {
        return false;
    }
    std::vector<std::size_t> renumbered(m_size, m_size); // old index -> new position
    for (std::size_t position = 0; position < m_size; ++position) {
        const std::size_t old = permutation[position];
        if (old >= m_size || renumbered[old] != m_size) {
            return false; // out of range or repeated: not a permutation
        }
        renumbered[old] = position;
    }
    m_nextCycle.clear();
    if (m_shuffle) {
        for (std::size_t& index : m_order) {
            index = renumbered[index]; // same order, other labels
        }
        return true;
    }
    // The order is the identity: it stays so, and the cursor follows its track (or, when that was
    // removed, the track that followed it).
    if (m_cursor) {
        m_cursor = *m_cursor < m_size ? renumbered[m_order[*m_cursor]] : m_size;
    }
    std::iota(m_order.begin(), m_order.end(), std::size_t{0});
    return true;
}

std::optional<std::size_t> PlayQueue::start() {
    if (m_size == 0) {
        return std::nullopt;
    }
    m_nextCycle.clear();
    m_gone = false;
    if (m_shuffle) {
        m_order = freshOrder(std::nullopt);
    }
    m_cursor = 0;
    return m_order.front();
}

void PlayQueue::setShuffle(bool enabled) {
    if (enabled == m_shuffle) {
        return;
    }
    const auto playing = current();
    m_shuffle = enabled;
    if (enabled) {
        rebuildOrder(playing); // the current track stays current, the rest is mixed after it
    } else {
        m_nextCycle.clear();
        m_order = freshOrder(std::nullopt); // identity
        if (playing) {
            m_cursor = *playing;
        } else if (m_gone) {
            m_gone = false; // the removed track's place has no meaning in the other order
            m_cursor.reset();
        }
    }
}

void PlayQueue::setRepeat(RepeatMode mode) {
    m_repeat = mode;
}

std::optional<std::size_t> PlayQueue::peekNext(Advance how) const {
    if (m_size == 0) {
        return std::nullopt;
    }
    if (!m_cursor) {
        return m_order.front();
    }
    if (m_repeat == RepeatMode::One && how == Advance::Natural && !m_gone) {
        return m_order[*m_cursor];
    }
    // After a removed current track the cursor already stands on the track that followed it.
    const std::size_t nextPosition = m_gone ? *m_cursor : *m_cursor + 1;
    if (nextPosition < m_size) {
        return m_order[nextPosition];
    }
    if (m_repeat != RepeatMode::All) {
        return std::nullopt;
    }
    if (!m_shuffle) {
        return m_order.front();
    }
    if (m_nextCycle.empty()) {
        m_nextCycle = freshOrder(m_order.back());
    }
    return m_nextCycle.front();
}

std::optional<std::size_t> PlayQueue::next(Advance how) {
    const auto target = peekNext(how);
    if (!target) {
        return std::nullopt;
    }
    if (!m_cursor) {
        m_cursor = 0;
    } else if (m_repeat == RepeatMode::One && how == Advance::Natural && !m_gone) {
        // Same track again.
    } else if (const std::size_t nextPosition = m_gone ? *m_cursor : *m_cursor + 1;
               nextPosition < m_size) {
        m_cursor = nextPosition;
    } else {
        if (m_shuffle) {
            m_order = std::move(m_nextCycle);
        }
        m_cursor = 0;
    }
    m_gone = false;
    m_nextCycle.clear();
    return target;
}

std::optional<std::size_t> PlayQueue::peekPrevious() const {
    if (!m_cursor) {
        return std::nullopt;
    }
    if (*m_cursor > 0) {
        return m_order[*m_cursor - 1];
    }
    if (m_repeat == RepeatMode::All) {
        return m_order.back();
    }
    return std::nullopt;
}

std::optional<std::size_t> PlayQueue::previous() {
    const auto target = peekPrevious();
    if (target) {
        m_cursor = *m_cursor > 0 ? *m_cursor - 1 : m_size - 1;
        m_gone = false;
        m_nextCycle.clear();
    }
    return target;
}

} // namespace pulse::playback
