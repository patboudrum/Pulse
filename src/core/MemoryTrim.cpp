#include "core/MemoryTrim.h"

#include <cstdlib> // defines __GLIBC__ on glibc: the test below needs a libc header before it

#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace pulse::core {

void releaseFreedMemory() {
#if defined(__GLIBC__)
    malloc_trim(0);
#endif
}

} // namespace pulse::core
