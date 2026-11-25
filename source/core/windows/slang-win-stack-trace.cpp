// slang-win-stack-trace.cpp
#include "core/slang-stack-trace.h"

#include <windows.h>

namespace Slang
{

/* static */ bool StackTraceUtil::isSupported()
{
    return true;
}

// We keep `capture` out of line so that it always owns exactly one stack frame. The frame count
// that it removes from the front of the trace would otherwise depend on the optimization level.
/* static */ SLANG_NO_INLINE void StackTraceUtil::capture(int skipFrameCount, StackTrace& outTrace)
{
    if (skipFrameCount < 0)
        skipFrameCount = 0;
    if (skipFrameCount > kMaxSkipFrameCount)
        skipFrameCount = kMaxSkipFrameCount;

    // The first frame that the system reports is this function, so we always remove one more
    // frame than the caller asked for.
    const ULONG hiddenFrameCount = ULONG(skipFrameCount) + 1;

    outTrace.frameCount = int(::RtlCaptureStackBackTrace(
        hiddenFrameCount,
        ULONG(StackTrace::kMaxFrameCount),
        outTrace.returnAddresses,
        nullptr));
}

/* static */ bool StackTraceUtil::findModule(const void* address, StackFrameModule& outModule)
{
    // A module handle on Windows is the address at which the module is loaded.
    HMODULE module = nullptr;
    const DWORD flags =
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
    if (!::GetModuleHandleExW(flags, reinterpret_cast<LPCWSTR>(address), &module) || !module)
        return false;

    outModule.offset = uintptr_t(address) - uintptr_t(module);
    outModule.moduleName[0] = 0;

    // We read the path into a fixed buffer because this code also runs after a crash, where it
    // must not allocate. A path that does not fit is cut at its end, which is where the file
    // name is, so we leave the name empty in that case instead of reporting a wrong one.
    static const DWORD kMaxPathLength = 1024;
    wchar_t path[kMaxPathLength];
    const DWORD pathLength = ::GetModuleFileNameW(module, path, kMaxPathLength);
    if (pathLength == 0 || pathLength >= kMaxPathLength)
        return true;

    DWORD nameStart = 0;
    for (DWORD i = 0; i < pathLength; ++i)
    {
        if (path[i] == L'\\' || path[i] == L'/')
            nameStart = i + 1;
    }

    // The module names that a report needs are ASCII. A character outside ASCII becomes `?`,
    // which keeps the conversion free of failure cases and of locale state.
    int nameLength = 0;
    for (DWORD i = nameStart; i < pathLength && nameLength < StackFrameModule::kMaxModuleNameLength;
         ++i)
    {
        const wchar_t c = path[i];
        outModule.moduleName[nameLength++] = (c < 0x80) ? char(c) : '?';
    }
    outModule.moduleName[nameLength] = 0;
    return true;
}

} // namespace Slang
