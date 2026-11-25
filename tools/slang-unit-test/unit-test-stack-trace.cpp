// unit-test-stack-trace.cpp

#include "core/slang-stack-trace.h"
#include "unit-test/slang-unit-test.h"

#include <string.h>

using namespace Slang;

// The result of the last `_captureHereAndInCaller` call. Storing to a volatile after the second
// capture gives that function an observable action that follows the call.
static volatile int g_capturedFrameCount = 0;

// Capture one trace that starts in this function and one that starts in its caller.
//
// The function stays out of line so that it owns a stack frame of its own. The volatile store
// after the second capture keeps that frame alive: without it, an optimizing compiler turns the
// second capture into a tail call, and the function's frame is gone before the stack is walked.
static SLANG_NO_INLINE void _captureHereAndInCaller(StackTrace& outHere, StackTrace& outCaller)
{
    StackTraceUtil::capture(0, outHere);
    StackTraceUtil::capture(1, outCaller);
    g_capturedFrameCount = outHere.frameCount + outCaller.frameCount;
}

// Every package that we ship can capture a stack: the crash report depends on it. A platform
// that is added to this list without a working `capture` fails here instead of silently
// producing reports that have no stack.
SLANG_UNIT_TEST(stackTraceIsSupportedOnShippedPlatforms, NoRenderApi)
{
#if SLANG_WINDOWS_FAMILY || SLANG_OSX || defined(__GLIBC__)
    SLANG_CHECK(StackTraceUtil::isSupported());
#endif
}

SLANG_UNIT_TEST(stackTraceCapture, NoRenderApi)
{
    StackTrace here;
    StackTrace caller;
    _captureHereAndInCaller(here, caller);

    if (!StackTraceUtil::isSupported())
    {
        SLANG_CHECK(here.frameCount == 0);
        SLANG_CHECK(caller.frameCount == 0);
        return;
    }

    SLANG_CHECK_ABORT(here.frameCount >= 2);
    SLANG_CHECK(here.frameCount <= StackTrace::kMaxFrameCount);
    SLANG_CHECK_ABORT(caller.frameCount >= 1);

    // Skipping one frame drops `_captureHereAndInCaller`, so the skipped trace starts at the
    // return address into this test, which is the second frame of the unskipped trace.
    SLANG_CHECK(caller.returnAddresses[0] == here.returnAddresses[1]);
}

SLANG_UNIT_TEST(stackTraceFindModule, NoRenderApi)
{
    // An address on the stack lies in no module on any platform.
    StackFrameModule module;
    int local = 0;
    SLANG_CHECK(!StackTraceUtil::findModule(&local, module));

    if (!StackTraceUtil::isSupported())
        return;

    StackTrace here;
    StackTrace caller;
    _captureHereAndInCaller(here, caller);
    SLANG_CHECK_ABORT(here.frameCount >= 1);

    // The innermost frame is code of this test binary, so it resolves to a named module, and
    // the name carries no directory.
    SLANG_CHECK_ABORT(StackTraceUtil::findModule(here.returnAddresses[0], module));
    SLANG_CHECK(module.moduleName[0] != 0);
    SLANG_CHECK(strchr(module.moduleName, '/') == nullptr);
    SLANG_CHECK(strchr(module.moduleName, '\\') == nullptr);

    // A function of this file is in the same module as a return address into this file, and
    // because the module starts before both, both offsets are positive.
    StackFrameModule functionModule;
    const void* functionAddress = reinterpret_cast<const void*>(&_captureHereAndInCaller);
    SLANG_CHECK_ABORT(StackTraceUtil::findModule(functionAddress, functionModule));
    SLANG_CHECK(strcmp(functionModule.moduleName, module.moduleName) == 0);
    SLANG_CHECK(functionModule.offset > 0);
    SLANG_CHECK(module.offset > 0);
}
