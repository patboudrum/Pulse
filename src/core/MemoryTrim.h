#pragma once

namespace pulse::core {

/// Hands the memory the program has freed back to the system. After a burst of work (a library
/// scan holds tens of MB of paths and tags for a few seconds) the C library keeps the freed pages
/// in its arenas and the process looks as big as it was at the peak for the rest of the session.
/// Call it once such a burst is over; it costs a few ms, so never in a loop. Only glibc (Linux)
/// has a way to ask; elsewhere it does nothing (the Windows heap returns memory by itself).
void releaseFreedMemory();

} // namespace pulse::core
