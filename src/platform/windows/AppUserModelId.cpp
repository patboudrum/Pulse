#include "platform/windows/AppUserModelId.h"

#include <shobjidl.h>

namespace pulse::platform {

bool setAppUserModelId(const QString& id) {
    return SUCCEEDED(SetCurrentProcessExplicitAppUserModelID(
        reinterpret_cast<PCWSTR>(id.utf16()))); // QString::utf16() is NUL-terminated
}

} // namespace pulse::platform
