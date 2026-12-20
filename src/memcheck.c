/*
 * memcheck.c - Leak and heap-corruption report using the MSVC debug CRT.
 */
#include "memcheck.h"

#if defined(IMGPROC_MEMCHECK) && defined(_MSC_VER) && defined(_DEBUG)

#include <crtdbg.h>
#include <stdio.h>
#include <stdlib.h>

static _CrtMemState g_start;
static const char *g_name = "program";
static int g_crt_errors = 0;   /* errors the debug CRT reported during the run */

/* Called for every debug-CRT report. Heap corruption found when a block is
 * freed (e.g. a write past its end) arrives here as an error; it is counted
 * and then printed as usual. */
static int __cdecl memcheck_hook(int report_type, char *message, int *return_value)
{
    (void)message;
    (void)return_value;
    if (report_type != _CRT_WARN) {
        g_crt_errors++;
    }
    return 0;   /* continue with the normal report */
}

static void memcheck_report(void)
{
    _CrtMemState end, diff;
    fflush(stdout);   /* keep the report on its own line after the program output */
    _CrtMemCheckpoint(&end);
    if (!_CrtCheckMemory() || g_crt_errors > 0) {
        fprintf(stderr, "MEMCHECK [%s]: FAIL - heap corruption detected (%d error report(s) from the "
                        "debug heap, e.g. a write past the end of a buffer)\n", g_name,
                g_crt_errors > 0 ? g_crt_errors : 1);
        fflush(stderr);
        return;
    }
    if (_CrtMemDifference(&diff, &g_start, &end) && diff.lCounts[_NORMAL_BLOCK] > 0) {
        fprintf(stderr, "MEMCHECK [%s]: FAIL - %lu block(s), %lu bytes never freed:\n", g_name,
                (unsigned long)diff.lCounts[_NORMAL_BLOCK], (unsigned long)diff.lSizes[_NORMAL_BLOCK]);
        _CrtMemDumpAllObjectsSince(&g_start);
    } else {
        fprintf(stderr, "MEMCHECK [%s]: OK - 0 leaked blocks, heap intact (%.1f MB allocated in total, "
                        "peak %.1f MB)\n", g_name, (double)end.lTotalCount / 1048576.0,
                (double)end.lHighWaterCount / 1048576.0);
    }
    fflush(stderr);
}

void memcheck_begin(const char *name)
{
    g_name = name;
    _CrtSetReportMode(_CRT_WARN, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_WARN, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportHook2(_CRT_RPTHOOK_INSTALL, memcheck_hook);
    _CrtMemCheckpoint(&g_start);
    atexit(memcheck_report);
}

int memcheck_enabled(void)
{
    return 1;
}

#else

void memcheck_begin(const char *name)
{
    (void)name;
}

int memcheck_enabled(void)
{
    return 0;
}

#endif

#include <stdlib.h>
static long fail_after = -1;

void mem_fail_after(long successful)
{
    fail_after = successful;
}

static int injected_failure(void)
{
    if (fail_after < 0) return 0;
    return fail_after-- == 0;
}

void *mem_alloc(size_t bytes)
{
    return injected_failure() ? NULL : malloc(bytes);
}

void *mem_calloc(size_t count, size_t bytes)
{
    return injected_failure() ? NULL : calloc(count,bytes);
}

void *mem_resize(void *ptr, size_t bytes)
{
    return injected_failure() ? NULL : realloc(ptr,bytes);
}
