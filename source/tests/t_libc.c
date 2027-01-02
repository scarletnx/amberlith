// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Before any header: gmtime_r, sockets and the clock are POSIX, which glibc and bionic hide from
// a strict C build without this. newlib on the consoles shows them anyway.
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <limits.h>
#include <math.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

// The socket suite's, which a C library with no network stack lacks: the GBA's newlib
#if __has_include(<sys/socket.h>)
#define LIBC_SOCKETS 1
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#else
#define LIBC_SOCKETS 0
#endif

// C11 atomics for the memory-ordering litmus cases in the system suite.
// A processor with no atomic add of its own (the DS's ARM9) would need a library for them, and has one core.
#if !defined(__STDC_NO_ATOMICS__) && __has_include(<stdatomic.h>) && __GCC_ATOMIC_INT_LOCK_FREE == 2
#define LIBC_ATOMICS 1
#include <stdatomic.h>
#else
#define LIBC_ATOMICS 0
#endif

// POSIX signals, pipes and poll for the system suite; bare-metal newlib lacks these.
#if __has_include(<signal.h>) && __has_include(<poll.h>) && __has_include(<fcntl.h>) && \
    __has_include(<sys/stat.h>)
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#ifdef AMBERLITH_PS4
// OpenOrbis's sa_sigaction names a member that its union does not have.
#undef sa_sigaction
#define sa_sigaction __sa_handler.__sa_sigaction
#endif
#if defined(SIGUSR1) && defined(SIGUSR2) && defined(SA_SIGINFO) && defined(SA_RESTART) && \
    defined(SA_RESETHAND)
#define LIBC_POSIX_SIGNALS 1
#else
#define LIBC_POSIX_SIGNALS 0
#endif
#define LIBC_POSIX_FS 1
#else
#define LIBC_POSIX_SIGNALS 0
#define LIBC_POSIX_FS 0
#endif

#include "../check.h"
#include "../libcmath.h"
#include "../libcref.h"
#include "../litmusref.h"
#include "../netref.h"
#include "../platform.h"
#include "../posixref.h"
#include "../report.h"
#include "tests.h"

// The C library, the same cases on every frontend (docs/families/Libc.md): what the C standard or
// POSIX defines, never what one library chose where the standard lets it (strerror's words, the
// sign a NaN prints with, %a's leading digit), so a console's newlib, Android's bionic and a PC's
// glibc all pass, and an emulator or a layer that answers otherwise is wrong. Three suites, by
// what each needs from the machine under the library: libc nothing but the library, system
// threads and a clock, socket the network stack on loopback. A frontend runs those it has.

// ---- libc: the library alone ----

static const char *const LIBC = "libc";

static void Integers(void) {
    static const char *const NAME = "snprintf formats integers with widths, precisions and flags";
    if (!ReportStart(LIBC, NAME)) {
        return;
    }
    char got[160];
    snprintf(got, sizeof(got), "%d|%5d|%-4d|%+05d|%x|%X|%o|%lld|%zu|%.3s|%c|%%", -42, 42, 7, 42,
             255u, 255u, 8u, -9000000000LL, (size_t)7, "abcdef", 'c');
    static const char *const WANT = "-42|   42|7   |+0042|ff|FF|10|-9000000000|7|abc|c|%";
    CHECK_TRUE(LIBC, NAME, CHECK_EXACT, strcmp(got, WANT) == 0, "got \"%s\", expected \"%s\"", got,
               WANT);
}

// %F is one of C99's formats, which a newlib built without them (_WANT_IO_C99_FORMATS undefined in
// its newlib.h: PSL1GHT's 1.20, VitaSDK's) does not know: it prints the letter and takes no
// argument, so every conversion after it reads the one before its own (docs/PS3.md, "Its C
// library"). There the case leaves %F out, and its line says so on a pass too.
#if defined(_NEWLIB_VERSION) && !defined(_WANT_IO_C99_FORMATS)
#define LIBC_NO_C99_FORMATS 1
#endif

static void Floats(void) {
    static const char *const NAME =
        "snprintf rounds floats to their precision, and words infinities and NaNs as C says";
    if (!ReportStart(LIBC, NAME)) {
        return;
    }
    // 2.5 and 0.125 are exact in binary, so their rounding is the half-to-even the library's
    // conversion of the exact value gives; NAN is a quiet NaN with its sign clear.
    char got[160];
#ifdef LIBC_NO_C99_FORMATS
    snprintf(got, sizeof(got), "%5.2f|%e|%g|%.0f|%.2f|%.3e|%f|%f|%f", 3.14159, 12345.678, 0.0001,
             2.5, 0.125, 1.0, (double)INFINITY, -(double)INFINITY, (double)NAN);
    static const char *const WANT = " 3.14|1.234568e+04|0.0001|2|0.12|1.000e+00|inf|-inf|nan";
    const bool passed = strcmp(got, WANT) == 0;
    char detail[384];
    snprintf(detail, sizeof(detail),
             "%s%s%s%s%sthis newlib has no C99 formats (_WANT_IO_C99_FORMATS undefined): "
             "%%F left out",
             passed ? "" : "got \"", passed ? "" : got, passed ? "" : "\", expected \"",
             passed ? "" : WANT, passed ? "" : "\"; ");
    ReportCase(LIBC, NAME, CHECK_EXACT, passed, detail);
#else
    snprintf(got, sizeof(got), "%5.2f|%e|%g|%.0f|%.2f|%.3e|%f|%f|%F|%f", 3.14159, 12345.678, 0.0001,
             2.5, 0.125, 1.0, (double)INFINITY, -(double)INFINITY, (double)INFINITY, (double)NAN);
    static const char *const WANT =
        " 3.14|1.234568e+04|0.0001|2|0.12|1.000e+00|inf|-inf|INF|nan";
    CHECK_TRUE(LIBC, NAME, CHECK_EXACT, strcmp(got, WANT) == 0, "got \"%s\", expected \"%s\"", got,
               WANT);
#endif
}

static void Scan(void) {
    static const char *const NAME = "sscanf reads an int, a double, a word, hex and the count";
    if (!ReportStart(LIBC, NAME)) {
        return;
    }
    int i = 0, x = 0, n = -1;
    double d = 0;
    char w[16] = "";
    const int r = sscanf("42 3.5 word 0x1f rest", "%d %lf %15s %x %n", &i, &d, w, &x, &n);
    char got[96];
    snprintf(got, sizeof(got), "%d|%d|%.3f|%s|%d|%d", r, i, d, w, x, n);
    static const char *const WANT = "4|42|3.500|word|31|17";
    CHECK_TRUE(LIBC, NAME, CHECK_EXACT, strcmp(got, WANT) == 0, "got \"%s\", expected \"%s\"", got,
               WANT);
}

/// The errno the C library's own functions set. On the PS2 that is not `errno`: ps2sdk's errno.h,
/// found before newlib's, makes `errno` a global of its own, which newlib's functions never set;
/// they set the one `__errno()` points at (docs/PS2.md, "Its errno").
#ifdef _EE
extern int *__errno(void);
static int *LibraryErrno(void) {
    return __errno();
}
#define ERRNO_SPLIT " (ps2sdk's errno.h, docs/PS2.md)"
#else
static int *LibraryErrno(void) {
    return &errno;
}
#define ERRNO_SPLIT ""
#endif

static void Parse(void) {
    static const char *const NAME =
        "strtod and strtol read hex floats, overflow with ERANGE and take base 0's prefixes";
    if (!ReportStart(LIBC, NAME)) {
        return;
    }
    char *end = NULL;
    errno = 0;
    const double hex = strtod("0x1.8p3", &end);
    const bool hex_whole = end != NULL && *end == '\0';
    errno = 0;
    *LibraryErrno() = 0;
    const double huge = strtod("1e400", NULL);
    const int huge_errno = errno;
    const int huge_library = *LibraryErrno();
    errno = 0;
    *LibraryErrno() = 0;
    const long big = strtol("99999999999999999999", NULL, 10);
    const int big_errno = errno;
    const int big_library = *LibraryErrno();
    const unsigned long minus_one = strtoul("-1", NULL, 10);
    const long hex_int = strtol("0x1F", NULL, 0);
    const long octal = strtol("017", NULL, 0);
    const double decimal = strtod("3.5", NULL);
    const bool right = hex == 12.0 && hex_whole && huge == HUGE_VAL && huge_errno == ERANGE &&
                       big == LONG_MAX && big_errno == ERANGE && minus_one == ULONG_MAX &&
                       hex_int == 31 && octal == 15 && decimal == 3.5;
    // Said when the program's errno is not the library's, so a failure for that alone reads as the
    // SDK's, a console's too, and not as the machine's
    char split[160] = "";
    if (huge_library != huge_errno || big_library != big_errno) {
        snprintf(split, sizeof(split),
                 "; the library's own errno, which this program's errno is not%s, held %d and %d",
                 ERRNO_SPLIT, huge_library, big_library);
    }
    CHECK_TRUE(LIBC, NAME, CHECK_EXACT, right,
               "0x1.8p3 gave %g%s; 1e400 gave %g with errno %d (ERANGE is %d); a long too large "
               "gave %ld with errno %d; -1 unsigned gave %lu; 0x1F and 017 in base 0 gave %ld and "
               "%ld; 3.5 gave %g%s",
               hex, hex_whole ? "" : " not read to its end", huge, huge_errno, ERANGE, big, big_errno,
               minus_one, hex_int, octal, decimal, split);
}

static void Strings(void) {
    static const char *const NAME =
        "the string functions compare, copy, search, span and move overlapping bytes";
    if (!ReportStart(LIBC, NAME)) {
        return;
    }
    char padded[8];
    memset(padded, 'x', sizeof(padded));
    strncpy(padded, "ab", 5);
    char moved[] = "abcdefgh";
    memmove(moved + 2, moved, 5);
    const char *const text = "the quick brown fox";
    const char *const found = strstr(text, "brown");
    const char *const first_o = strchr(text, 'o');
    const char *const last_o = strrchr(text, 'o');
    const bool right = strcmp("abc", "abd") < 0 && strcmp("b", "a") > 0 && strcmp("x", "x") == 0 &&
                       strncmp("abcdef", "abcxyz", 3) == 0 && memcmp(padded, "ab\0\0\0xxx", 8) == 0 &&
                       strcmp(moved, "ababcdeh") == 0 && found == text + 10 &&
                       first_o == text + 12 && last_o == text + 17 &&
                       strspn("aabbcd", "ab") == 4 && strcspn("hello, world", ", ") == 5 &&
                       strlen(text) == 19;
    CHECK_TRUE(LIBC, NAME, CHECK_EXACT, right,
               "memmove gave \"%s\", expected \"ababcdeh\"; strstr, strchr and strrchr at %ld, %ld "
               "and %ld, expected 10, 12 and 17; strspn %zu, strcspn %zu, expected 4 and 5",
               moved, found != NULL ? (long)(found - text) : -1L,
               first_o != NULL ? (long)(first_o - text) : -1L,
               last_o != NULL ? (long)(last_o - text) : -1L, strspn("aabbcd", "ab"),
               strcspn("hello, world", ", "));
}

static int CompareInts(const void *a, const void *b) {
    const int x = *(const int *)a;
    const int y = *(const int *)b;
    return (x > y) - (x < y);
}

static void Sort(void) {
    static const char *const NAME = "qsort orders sixteen integers and bsearch finds each";
    if (!ReportStart(LIBC, NAME)) {
        return;
    }
    int values[16] = { 13, -4, 7, 0, 99, 13, -100, 42, 5, 8, -1, 64, 3, 27, 1, 2 };
    qsort(values, 16, sizeof(values[0]), CompareInts);
    static const int SORTED[16] = { -100, -4, -1, 0, 1, 2, 3, 5, 7, 8, 13, 13, 27, 42, 64, 99 };
    int found = 0;
    for (int i = 0; i < 16; ++i) {
        found += bsearch(&SORTED[i], values, 16, sizeof(values[0]), CompareInts) != NULL;
    }
    const int missing = 6;
    const bool right = memcmp(values, SORTED, sizeof(SORTED)) == 0 && found == 16 &&
                       bsearch(&missing, values, 16, sizeof(values[0]), CompareInts) == NULL;
    CHECK_TRUE(LIBC, NAME, CHECK_EXACT, right,
               "sorted %d %d %d %d ... %d %d, bsearch found %d of 16", values[0], values[1],
               values[2], values[3], values[14], values[15], found);
}

static int CompareKeys(const void *a, const void *b) {
    const uint8_t x = ((const LibcRecord *)a)->key;
    const uint8_t y = ((const LibcRecord *)b)->key;
    return (x > y) - (x < y);
}

static void Ties(void) {
    static const char *const NAME =
        "qsort sorts three-byte records by a key four share, each record whole and kept once";
    if (!ReportStart(LIBC, NAME)) {
        return;
    }
    // Which of four records with one key comes first is the library's choice, so the judge takes
    // any order of them (libcref.c).
    LibcRecord records[LIBC_TIED_RECORDS];
    LibcTiedRecords(records);
    qsort(records, LIBC_TIED_RECORDS, sizeof(records[0]), CompareKeys);
    char said[160];
    const bool passed = LibcJudgeTiedSort(records, said, sizeof(said));
    CHECK_TRUE(LIBC, NAME, CHECK_EXACT, passed, "%s", said);
}

static jmp_buf jump;

static void JumpBack(int value) {
    longjmp(jump, value);
}

static void Jumps(void) {
    static const char *const NAME = "setjmp returns twice, with longjmp's value, and 1 for 0";
    if (!ReportStart(LIBC, NAME)) {
        return;
    }
    // Static: a local changed between setjmp and longjmp has no value C promises after it.
    static volatile int first, second, third, stage;
    first = second = third = -1;
    stage = 0;
    const int a = setjmp(jump);
    if (stage == 0) {
        first = a;
        stage = 1;
        JumpBack(7);
    }
    if (stage == 1) {
        second = a;
        stage = 2;
        JumpBack(0);
    }
    third = a;
    CHECK_TRUE(LIBC, NAME, CHECK_EXACT, first == 0 && second == 7 && third == 1,
               "setjmp returned %d, then %d after longjmp 7, then %d after longjmp 0; expected 0, "
               "7 and 1",
               first, second, third);
}

static void Dates(void) {
    static const char *const NAME = "gmtime_r and strftime write a fixed time in the C locale";
    if (!ReportStart(LIBC, NAME)) {
        return;
    }
    // A program starts in the C locale whatever its environment says, so the names are English.
    const time_t when = 1700000000;
    struct tm tm;
    memset(&tm, 0, sizeof(tm));
    const bool converted = gmtime_r(&when, &tm) != NULL;
    char got[64] = "";
    strftime(got, sizeof(got), "%Y-%m-%dT%H:%M:%S %a %b %j %u", &tm);
    static const char *const WANT = "2023-11-14T22:13:20 Tue Nov 318 2";
    CHECK_TRUE(LIBC, NAME, CHECK_EXACT, converted && strcmp(got, WANT) == 0,
               "gmtime_r %s, strftime gave \"%s\", expected \"%s\"",
               converted ? "converted" : "returned NULL", got, WANT);
}

/// How far apart two doubles are in units in the last place, by their ordered bit patterns.
static uint64_t UlpDistance64(double produced, double expected) {
    int64_t a, b;
    memcpy(&a, &produced, sizeof(a));
    memcpy(&b, &expected, sizeof(b));
    if (a < 0) {
        a = INT64_MIN - a;
    }
    if (b < 0) {
        b = INT64_MIN - b;
    }
    return a > b ? (uint64_t)a - (uint64_t)b : (uint64_t)b - (uint64_t)a;
}

static double VD(double x) {
    volatile double v = x;
    return v;
}

static float VF(float x) {
    volatile float v = x;
    return v;
}

// The budget of a float function in units in the last place. The PS2's float is the EE's unit,
// which truncates and whose multiplier gives some exact products one unit low: logf(10) there comes
// out 2 units off (docs/PS2.md, "Its floats"), derived from its instructions; no console ran it.
#ifdef _EE
#define LIBM_FLOAT_ULPS 2u
#define LIBM_BOUND "a float within 2 ulp on the PS2, a double within 1"
#define LIBM_ALL_IN "every function within 1 ulp"
#else
#define LIBM_FLOAT_ULPS 1u
#endif

// The PS3's libm is newlib 1.20's mathfp (PSL1GHT's libm.a), whose sine reduces its argument by one
// double pi and so comes out tens of ulp from the correctly rounded value, the same on every
// console: there sin and cos are held to mathfp's own bits (libcmath.h's MATH_MATHFP), which test
// the machine's arithmetic bit for bit, derived from mathfp's source and the toolchain's object
// (docs/PS3.md, "Its C library"); no console ran it yet.
#ifdef __lv2ppu__
#define LIBM_MATHFP 1
#define LIBM_BOUND "sin and cos as newlib 1.20's mathfp gives them (derived), the rest within 1 ulp"
#define LIBM_ALL_IN "each as expected"
#endif

/// true for a function whose expected value on this machine is its library's own, not the
/// correctly rounded one
static bool LibmOwnBits(const char *fn) {
#ifdef LIBM_MATHFP
    return strcmp(fn, "sin") == 0 || strcmp(fn, "cos") == 0;
#else
    (void)fn;
    return false;
#endif
}

static void Libm(void) {
    static const char *const NAME = "libm is within 1 ulp of the correctly rounded results";
    if (!ReportStart(LIBC, NAME)) {
        return;
    }
    char off[384] = "";
    size_t used = 0;
    int wrong = 0;
    // the functions past 1 ulp that their budget lets pass: a float on the PS2
    char wide[192] = "";
    size_t wide_used = 0;
#define CHECK_DOUBLE(fn, call, bits)                                                              \
    if (!LibmOwnBits(#fn)) {                                                                      \
        const uint64_t want_ = (bits);                                                            \
        double expected_;                                                                         \
        memcpy(&expected_, &want_, sizeof(expected_));                                            \
        const uint64_t ulps_ = UlpDistance64((call), expected_);                                  \
        if (ulps_ > 1u) {                                                                         \
            ++wrong;                                                                              \
            used += (size_t)snprintf(off + used, sizeof(off) - used, "%s%s %llu ulp", used ? ", " \
                                     : "", #fn, (unsigned long long)ulps_);                       \
        }                                                                                         \
    }
#define CHECK_FLOAT(fn, call, bits)                                                               \
    {                                                                                             \
        const uint32_t want_ = (bits);                                                            \
        float expected_;                                                                          \
        memcpy(&expected_, &want_, sizeof(expected_));                                            \
        const uint32_t ulps_ = CheckFloatUlpDistance((call), expected_);                          \
        if (ulps_ > LIBM_FLOAT_ULPS) {                                                            \
            ++wrong;                                                                              \
            used += (size_t)snprintf(off + used, sizeof(off) - used, "%s%s %lu ulp", used ? ", " \
                                     : "", #fn, (unsigned long)ulps_);                            \
        } else if (ulps_ > 1u) {                                                                  \
            wide_used += (size_t)snprintf(wide + wide_used, sizeof(wide) - wide_used,             \
                                          "%s%s %lu ulp", wide_used ? ", " : "", #fn,             \
                                          (unsigned long)ulps_);                                  \
        }                                                                                         \
    }
    MATH_DOUBLES(CHECK_DOUBLE)
    MATH_FLOATS(CHECK_FLOAT)
#ifdef LIBM_MATHFP
    // the library's own bits, exactly: a distance from them is the machine's
#define CHECK_OWN_DOUBLE(fn, call, bits)                                                          \
    {                                                                                             \
        const uint64_t want_ = (bits);                                                            \
        double expected_;                                                                         \
        memcpy(&expected_, &want_, sizeof(expected_));                                            \
        const uint64_t ulps_ = UlpDistance64((call), expected_);                                  \
        if (ulps_ != 0u) {                                                                        \
            ++wrong;                                                                              \
            used += (size_t)snprintf(off + used, sizeof(off) - used,                              \
                                     "%s%s %llu ulp from mathfp's", used ? ", " : "", #fn,        \
                                     (unsigned long long)ulps_);                                  \
        }                                                                                         \
    }
    MATH_MATHFP(CHECK_OWN_DOUBLE)
#undef CHECK_OWN_DOUBLE
#endif
#undef CHECK_DOUBLE
#undef CHECK_FLOAT
#ifdef LIBM_BOUND
    // The name says 1 ulp, as earlier versions' reports have it: the line says the bound in effect,
    // on a pass too
    char detail[768];
    if (wrong == 0) {
        snprintf(detail, sizeof(detail), "%s: %s", LIBM_BOUND,
                 wide_used ? wide : LIBM_ALL_IN);
    } else {
        snprintf(detail, sizeof(detail), "%d functions past it, %s: %s%s%s", wrong, LIBM_BOUND,
                 off, wide_used ? "; within it: " : "", wide);
    }
    ReportCase(LIBC, NAME, CHECK_ULP, wrong == 0, detail);
#else
    (void)wide_used;
    CHECK_TRUE(LIBC, NAME, CHECK_ULP, wrong == 0, "%d functions more than 1 ulp off: %s", wrong,
               off);
#endif
}

void RunLibc(void) {
    Integers();
    Floats();
    Scan();
    Parse();
    Strings();
    Sort();
    Ties();
    Jumps();
    Dates();
    Libm();
}

// ---- system: threads, their keys and locals, and the clock ----

static const char *const SYSTEM = "system";

#define THREADS 4
#define ADDS 10000

static struct {
    pthread_mutex_t mutex;
    long sum;
    pthread_key_t key;
    pthread_mutex_t counted;
    int destructors;
    int own_locals;
} shared = { .mutex = PTHREAD_MUTEX_INITIALIZER, .counted = PTHREAD_MUTEX_INITIALIZER };

static _Thread_local int thread_index = -1;

static void CountDestructor(void *value) {
    (void)value;
    pthread_mutex_lock(&shared.counted);
    ++shared.destructors;
    pthread_mutex_unlock(&shared.counted);
}

static void *Adder(void *argument) {
    const int index = (int)(intptr_t)argument;
    thread_index = index;
    pthread_setspecific(shared.key, (void *)(intptr_t)(index + 1));
    for (int k = 0; k < ADDS; ++k) {
        pthread_mutex_lock(&shared.mutex);
        ++shared.sum;
        pthread_mutex_unlock(&shared.mutex);
    }
    if (thread_index == index) {
        pthread_mutex_lock(&shared.counted);
        ++shared.own_locals;
        pthread_mutex_unlock(&shared.counted);
    }
    return NULL;
}

static void Threads(void) {
    static const char *const NAME =
        "four threads add under one mutex, a key's destructor runs for each, each keeps its own "
        "thread-local";
    if (!ReportStart(SYSTEM, NAME)) {
        return;
    }
    shared.sum = 0;
    shared.destructors = 0;
    shared.own_locals = 0;
    char failed[96] = "";
    int made = 0;
    int r = pthread_key_create(&shared.key, CountDestructor);
    if (r == ENOSYS) {
        // A C library with no thread keys (libctru's, the 3DS's) cannot be asked this question
        ReportSkip(SYSTEM, NAME, REPORT_REASON_UNAVAILABLE,
                   "pthread_key_create answered ENOSYS: this C library has no thread keys");
        return;
    }
    if (r != 0) {
        snprintf(failed, sizeof(failed), "pthread_key_create returned %d; ", r);
    } else {
        pthread_t threads[THREADS];
        for (; made < THREADS; ++made) {
            r = pthread_create(&threads[made], NULL, Adder, (void *)(intptr_t)made);
            if (r != 0) {
                snprintf(failed, sizeof(failed), "pthread_create of thread %d returned %d; ", made,
                         r);
                break;
            }
        }
        for (int i = 0; i < made; ++i) {
            pthread_join(threads[i], NULL);
        }
        pthread_key_delete(shared.key);
    }
    CHECK_TRUE(SYSTEM, NAME, CHECK_EXACT,
               failed[0] == '\0' && shared.sum == THREADS * ADDS &&
                   shared.destructors == THREADS && shared.own_locals == THREADS &&
                   thread_index == -1,
               "%sthe sum is %ld, expected %d; the destructor ran %d times and %d threads kept "
               "their own thread-local, expected %d each; this thread's is %d, expected -1",
               failed, shared.sum, THREADS * ADDS, shared.destructors, shared.own_locals, THREADS,
               thread_index);
}

static void Clock(void) {
    static const char *const NAME = "the monotonic clock moves forward over a 20 ms sleep";
    if (!ReportStart(SYSTEM, NAME)) {
        return;
    }
    struct timespec before, after;
    const struct timespec nap = { 0, 20000000 };
    const int read_before = clock_gettime(CLOCK_MONOTONIC, &before);
    if (read_before != 0 && errno == ENOSYS) {
        // A C library with no monotonic clock (devkitARM's on the DS) cannot be asked this question
        ReportSkip(SYSTEM, NAME, REPORT_REASON_UNAVAILABLE,
                   "clock_gettime(CLOCK_MONOTONIC) answered ENOSYS: this C library has no "
                   "monotonic clock");
        return;
    }
    const int slept = nanosleep(&nap, NULL);
    const int read_after = clock_gettime(CLOCK_MONOTONIC, &after);
    const long long ns = (long long)(after.tv_sec - before.tv_sec) * 1000000000LL +
                         (after.tv_nsec - before.tv_nsec);
    CHECK_TRUE(SYSTEM, NAME, CHECK_EXACT,
               read_before == 0 && read_after == 0 && slept == 0 && ns >= 20000000LL,
               "clock_gettime returned %d and %d, nanosleep %d; the clock moved %lld ns, expected "
               "20000000 or more",
               read_before, read_after, slept, ns);
}

// ---- system: condition variables, POSIX signals/syscalls and memory-ordering litmus ----

static struct {
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    uint32_t waiting;
    uint32_t woken;
    bool go;
} cond_shared;

static void *CondWaiter(void *argument) {
    (void)argument;
    pthread_mutex_lock(&cond_shared.mutex);
    ++cond_shared.waiting;
    while (!cond_shared.go) {
        pthread_cond_wait(&cond_shared.cond, &cond_shared.mutex);
    }
    ++cond_shared.woken;
    pthread_mutex_unlock(&cond_shared.mutex);
    return NULL;
}

/// What CondSteps found, and where it stands: in a thread of its own, since a wait that the library never
/// ends would otherwise hold the whole run.
static PosixCondSeen cond_seen;
static struct timespec cond_start;
static const char *volatile cond_step;
static volatile bool cond_done;

static void *CondSteps(void *argument) {
    (void)argument;
    struct timespec deadline = cond_start;
    deadline.tv_nsec += 20000000L;
    if (deadline.tv_nsec >= 1000000000L) {
        deadline.tv_sec += 1;
        deadline.tv_nsec -= 1000000000L;
    }
    pthread_mutex_lock(&cond_shared.mutex);
    int tw = 0;
    do {
        tw = pthread_cond_timedwait(&cond_shared.cond, &cond_shared.mutex, &deadline);
    } while (tw == 0 && !cond_shared.go);
    pthread_mutex_unlock(&cond_shared.mutex);
    cond_seen.timedwait_etimedout = (tw == ETIMEDOUT);

    cond_step = "a broadcast to two waiters";
    pthread_t waiters[2];
    int made = 0;
    for (; made < 2; ++made) {
        if (pthread_create(&waiters[made], NULL, CondWaiter, NULL) != 0) {
            break;
        }
    }
    if (made == 2) {
        const struct timespec tick = { 0, 1000000L };
        for (int ms = 0; ms < 2000; ++ms) {
            pthread_mutex_lock(&cond_shared.mutex);
            const uint32_t ready = cond_shared.waiting;
            pthread_mutex_unlock(&cond_shared.mutex);
            if (ready == 2u) {
                break;
            }
            nanosleep(&tick, NULL);
        }
        pthread_mutex_lock(&cond_shared.mutex);
        cond_shared.go = true;
        cond_seen.broadcast_rc = pthread_cond_broadcast(&cond_shared.cond);
        pthread_mutex_unlock(&cond_shared.mutex);
    } else {
        pthread_mutex_lock(&cond_shared.mutex);
        cond_shared.go = true;
        pthread_cond_broadcast(&cond_shared.cond);
        pthread_mutex_unlock(&cond_shared.mutex);
        cond_seen.broadcast_rc = -1;
    }
    for (int i = 0; i < made; ++i) {
        pthread_join(waiters[i], NULL);
    }
    cond_seen.woken = cond_shared.woken;
    cond_done = true;
    return NULL;
}

static void CondWaitAndBroadcast(void) {
    static const char *const NAME =
        "pthread_cond_timedwait times out with ETIMEDOUT and broadcast wakes two waiters";
    if (!ReportStart(SYSTEM, NAME)) {
        return;
    }
    struct timespec now;
    if (clock_gettime(CLOCK_REALTIME, &now) != 0 && errno == ENOSYS) {
        ReportSkip(SYSTEM, NAME, REPORT_REASON_UNAVAILABLE,
                   "clock_gettime(CLOCK_REALTIME) answered ENOSYS");
        return;
    }
    if (pthread_mutex_init(&cond_shared.mutex, NULL) != 0) {
        ReportSkip(SYSTEM, NAME, REPORT_REASON_UNAVAILABLE, "pthread_mutex_init failed");
        return;
    }
    if (pthread_cond_init(&cond_shared.cond, NULL) != 0) {
        pthread_mutex_destroy(&cond_shared.mutex);
        ReportSkip(SYSTEM, NAME, REPORT_REASON_UNAVAILABLE, "pthread_cond_init failed");
        return;
    }
    cond_shared.waiting = 0u;
    cond_shared.woken = 0u;
    cond_shared.go = false;

    cond_seen = (PosixCondSeen){ .expected_waiters = 2u };
    cond_start = now;
    cond_step = "a timed wait of 20 ms";
    cond_done = false;
    pthread_t steps;
    if (pthread_create(&steps, NULL, CondSteps, NULL) != 0) {
        ReportSkip(SYSTEM, NAME, REPORT_REASON_UNAVAILABLE, "pthread_create failed");
        return;
    }
    const struct timespec look = { 0, 5000000L };
    for (unsigned looks = 0; looks < 1000u && !cond_done; ++looks) {
        nanosleep(&look, NULL);
    }
    if (!cond_done) {
        // The thread stays where it waits, with what it waits on, until the program ends.
        CHECK_TRUE(SYSTEM, NAME, CHECK_EXACT, false, "%s did not come back within 5 s", cond_step);
        return;
    }
    pthread_join(steps, NULL);
    const PosixCondSeen seen = cond_seen;
    pthread_cond_destroy(&cond_shared.cond);
    pthread_mutex_destroy(&cond_shared.mutex);

    char said[192];
    const bool passed = PosixJudgeCond(&seen, said, sizeof(said));
    CHECK_TRUE(SYSTEM, NAME, CHECK_EXACT, passed, "%s", said);
}

#if LIBC_POSIX_SIGNALS

static volatile sig_atomic_t posix_sig_count;
static volatile sig_atomic_t posix_sig_last;
static volatile sig_atomic_t posix_sig_pid;
static volatile sig_atomic_t posix_sig_order;
static volatile sig_atomic_t posix_sig_unblocked_at;
static volatile sig_atomic_t posix_sig_reset_ran;
static volatile sig_atomic_t posix_sig_thread_ran;
static volatile sig_atomic_t posix_sig_thread_matched;
static pthread_t posix_sig_target_thread;

static void PosixSigInfoHandler(int sig, siginfo_t *info, void *uc) {
    (void)uc;
    posix_sig_count = posix_sig_count + 1;
    posix_sig_last = sig;
    posix_sig_pid = info != NULL ? (sig_atomic_t)info->si_pid : -1;
}

static void PosixOrderedHandler(int sig) {
    (void)sig;
    posix_sig_order = posix_sig_order + 1;
    posix_sig_unblocked_at = posix_sig_order;
}

static void PosixResetHandler(int sig) {
    (void)sig;
    posix_sig_reset_ran = posix_sig_reset_ran + 1;
}

static void PosixThreadSigHandler(int sig) {
    (void)sig;
    posix_sig_thread_matched = pthread_equal(pthread_self(), posix_sig_target_thread) ? 1 : 0;
    posix_sig_thread_ran = 1;
}

static struct {
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    bool ready;
} posix_thread_sync;

static void *PosixSigWaiter(void *argument) {
    (void)argument;
    posix_sig_target_thread = pthread_self();
    pthread_mutex_lock(&posix_thread_sync.mutex);
    posix_thread_sync.ready = true;
    pthread_cond_signal(&posix_thread_sync.cond);
    pthread_mutex_unlock(&posix_thread_sync.mutex);
    const struct timespec tick = { 0, 1000000L };
    for (int ms = 0; ms < 5000 && !posix_sig_thread_ran; ++ms) {
        nanosleep(&tick, NULL);
    }
    return NULL;
}

static void PosixSignals(void) {
    static const char *const NAME =
        "POSIX signals deliver SA_SIGINFO, queue under sigprocmask, reset on SA_RESETHAND and "
        "target a thread via pthread_kill";
    if (!ReportStart(SYSTEM, NAME)) {
        return;
    }
    struct sigaction old_usr1, old_usr2;
    sigset_t old_mask;
    if (sigaction(SIGUSR1, NULL, &old_usr1) != 0 || sigaction(SIGUSR2, NULL, &old_usr2) != 0 ||
        sigprocmask(SIG_SETMASK, NULL, &old_mask) != 0) {
        ReportSkip(SYSTEM, NAME, REPORT_REASON_UNAVAILABLE,
                   "sigaction or sigprocmask is unavailable on this machine");
        return;
    }

    PosixSignalsSeen seen = { 0 };
    const pid_t pid = getpid();
    seen.expected_sig = SIGUSR1;
    seen.expected_pid = (int64_t)pid;

    posix_sig_count = 0;
    posix_sig_last = 0;
    posix_sig_pid = -1;
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = PosixSigInfoHandler;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR1, &sa, NULL);
    seen.kill_rc = kill(pid, SIGUSR1);
    seen.siginfo_count = (uint32_t)posix_sig_count;
    seen.siginfo_sig = (int)posix_sig_last;
    seen.siginfo_pid = (int64_t)posix_sig_pid;

    // Block SIGUSR2, send it, verify it is pending and held, then unblock and verify ordering.
    posix_sig_order = 0;
    posix_sig_unblocked_at = 0;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = PosixOrderedHandler;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR2, &sa, NULL);
    sigset_t usr2_set, pend;
    sigemptyset(&usr2_set);
    sigaddset(&usr2_set, SIGUSR2);
    sigprocmask(SIG_BLOCK, &usr2_set, NULL);
    kill(pid, SIGUSR2);
    posix_sig_order = 1;
    sigemptyset(&pend);
    seen.pending_while_blocked = (sigpending(&pend) == 0 && sigismember(&pend, SIGUSR2) == 1);
    seen.ran_while_blocked = (posix_sig_unblocked_at != 0);
    sigprocmask(SIG_UNBLOCK, &usr2_set, NULL);
    posix_sig_order = posix_sig_order + 1;
    seen.ran_after_unblock = (posix_sig_unblocked_at != 0);
    seen.unblock_order_ok = (posix_sig_unblocked_at == 2 && posix_sig_order == 3);

    // SA_RESETHAND: handler runs once and reverts to SIG_DFL.
    posix_sig_reset_ran = 0;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = PosixResetHandler;
    sa.sa_flags = SA_RESETHAND;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR1, &sa, NULL);
    kill(pid, SIGUSR1);
    struct sigaction after_reset;
    seen.resethand_ran = (posix_sig_reset_ran == 1);
    seen.resethand_reset_to_dfl =
        (sigaction(SIGUSR1, NULL, &after_reset) == 0 && after_reset.sa_handler == SIG_DFL);

    // pthread_kill to a worker thread executes the handler on that worker thread.
    posix_sig_thread_ran = 0;
    posix_sig_thread_matched = 0;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = PosixThreadSigHandler;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR2, &sa, NULL);
    pthread_mutex_init(&posix_thread_sync.mutex, NULL);
    pthread_cond_init(&posix_thread_sync.cond, NULL);
    posix_thread_sync.ready = false;
    pthread_t worker;
    if (pthread_create(&worker, NULL, PosixSigWaiter, NULL) == 0) {
        pthread_mutex_lock(&posix_thread_sync.mutex);
        while (!posix_thread_sync.ready) {
            pthread_cond_wait(&posix_thread_sync.cond, &posix_thread_sync.mutex);
        }
        pthread_mutex_unlock(&posix_thread_sync.mutex);
        seen.thread_kill_rc = pthread_kill(worker, SIGUSR2);
        pthread_join(worker, NULL);
        seen.thread_handler_on_target = (posix_sig_thread_ran == 1 && posix_sig_thread_matched == 1);
    } else {
        seen.thread_kill_rc = -1;
    }
    pthread_cond_destroy(&posix_thread_sync.cond);
    pthread_mutex_destroy(&posix_thread_sync.mutex);

    sigaction(SIGUSR1, &old_usr1, NULL);
    sigaction(SIGUSR2, &old_usr2, NULL);
    sigprocmask(SIG_SETMASK, &old_mask, NULL);

    char said[192];
    const bool passed = PosixJudgeSignals(&seen, said, sizeof(said));
    CHECK_TRUE(SYSTEM, NAME, CHECK_EXACT, passed, "%s", said);
}

static volatile sig_atomic_t posix_susp_handled;
static pthread_t posix_susp_main_thread;

static void PosixSuspendHandler(int sig) {
    (void)sig;
    posix_susp_handled = posix_susp_handled + 1;
}

static void *PosixSuspendSender(void *argument) {
    (void)argument;
    const struct timespec wait_time = { 0, 30000000L };
    nanosleep(&wait_time, NULL);
    pthread_kill(posix_susp_main_thread, SIGUSR1);
    return NULL;
}

static void PosixSigSuspend(void) {
    static const char *const NAME =
        "sigsuspend returns EINTR with the signal mask restored and leaves subsequent poll clean";
    if (!ReportStart(SYSTEM, NAME)) {
        return;
    }
    int fds[2];
    if (pipe(fds) != 0) {
        ReportSkip(SYSTEM, NAME, REPORT_REASON_UNAVAILABLE, "pipe() is unavailable");
        return;
    }
    struct sigaction old_usr1;
    sigset_t old_mask;
    sigaction(SIGUSR1, NULL, &old_usr1);
    sigprocmask(SIG_SETMASK, NULL, &old_mask);

    posix_susp_handled = 0;
    posix_susp_main_thread = pthread_self();
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = PosixSuspendHandler;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR1, &sa, NULL);

    sigset_t block_usr1, empty_mask, after_mask;
    sigemptyset(&block_usr1);
    sigaddset(&block_usr1, SIGUSR1);
    sigprocmask(SIG_BLOCK, &block_usr1, NULL);

    PosixSigSuspendSeen seen = { 0 };
    pthread_t sender;
    if (pthread_create(&sender, NULL, PosixSuspendSender, NULL) == 0) {
        sigemptyset(&empty_mask);
        errno = 0;
        seen.suspend_rc = sigsuspend(&empty_mask);
        seen.suspend_eintr = (errno == EINTR);
        seen.handled = (uint32_t)posix_susp_handled;
        sigemptyset(&after_mask);
        seen.mask_restored = (sigprocmask(SIG_SETMASK, NULL, &after_mask) == 0 &&
                              sigismember(&after_mask, SIGUSR1) == 1);
        pthread_join(sender, NULL);
    }

    // After sigsuspend returns, poll on an empty pipe must wait out its timeout cleanly.
    struct pollfd pfd = { .fd = fds[0], .events = POLLIN, .revents = 0 };
    seen.poll_rc = poll(&pfd, 1, 30);
    seen.poll_revents = pfd.revents;

    close(fds[0]);
    close(fds[1]);
    sigaction(SIGUSR1, &old_usr1, NULL);
    sigprocmask(SIG_SETMASK, &old_mask, NULL);

    char said[192];
    const bool passed = PosixJudgeSigSuspend(&seen, said, sizeof(said));
    CHECK_TRUE(SYSTEM, NAME, CHECK_EXACT, passed, "%s", said);
}

static volatile sig_atomic_t posix_restart_handled;
static volatile sig_atomic_t posix_eintr_handled;
static volatile sig_atomic_t posix_sleep_handled;
static pthread_t posix_restart_reader_thread;
static pthread_t posix_restart_sleeper_thread;
static int posix_restart_fds[2];
static volatile int posix_restart_phase;
static volatile int64_t posix_restart_rc[2];
static volatile int posix_restart_err[2];
static volatile char posix_restart_byte;

static void PosixRestartUsr1(int sig) {
    (void)sig;
    posix_restart_handled = posix_restart_handled + 1;
}

static void PosixRestartUsr2(int sig) {
    (void)sig;
    posix_eintr_handled = posix_eintr_handled + 1;
}

static void PosixSleepUsr1(int sig) {
    (void)sig;
    posix_sleep_handled = posix_sleep_handled + 1;
}

static void *PosixRestartReader(void *argument) {
    (void)argument;
    posix_restart_reader_thread = pthread_self();
    for (int i = 0; i < 2; ++i) {
        char ch = 0;
        posix_restart_phase = i + 1;
        errno = 0;
        const ssize_t r = read(posix_restart_fds[0], &ch, 1u);
        posix_restart_err[i] = errno;
        if (i == 0) {
            posix_restart_byte = ch;
        }
        posix_restart_rc[i] = (int64_t)r;
        const struct timespec tick = { 0, 1000000L };
        while (posix_restart_phase == i + 1) {
            nanosleep(&tick, NULL);
        }
    }
    return NULL;
}

static void *PosixSleepAlarm(void *argument) {
    (void)argument;
    const struct timespec wait_time = { 0, 50000000L };
    nanosleep(&wait_time, NULL);
    pthread_kill(posix_restart_sleeper_thread, SIGUSR1);
    return NULL;
}

static void PosixRestart(void) {
    static const char *const NAME =
        "SA_RESTART restarts a blocked pipe read, a plain handler yields EINTR, and nanosleep "
        "always returns EINTR with time remaining";
    if (!ReportStart(SYSTEM, NAME)) {
        return;
    }
    if (pipe(posix_restart_fds) != 0) {
        ReportSkip(SYSTEM, NAME, REPORT_REASON_UNAVAILABLE, "pipe() is unavailable");
        return;
    }
    struct sigaction old_usr1, old_usr2;
    sigset_t old_mask;
    sigaction(SIGUSR1, NULL, &old_usr1);
    sigaction(SIGUSR2, NULL, &old_usr2);
    sigprocmask(SIG_SETMASK, NULL, &old_mask);

    posix_restart_handled = 0;
    posix_eintr_handled = 0;
    posix_sleep_handled = 0;
    posix_restart_phase = 0;
    posix_restart_rc[0] = -99;
    posix_restart_rc[1] = -99;
    posix_restart_err[0] = 0;
    posix_restart_err[1] = 0;
    posix_restart_byte = 0;

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = PosixRestartUsr1;
    sa.sa_flags = SA_RESTART;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR1, &sa, NULL);

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = PosixRestartUsr2;
    sa.sa_flags = 0;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR2, &sa, NULL);

    PosixRestartSeen seen = { 0 };
    const struct timespec tick = { 0, 1000000L };
    const struct timespec settle = { 0, 40000000L };
    pthread_t reader;
    if (pthread_create(&reader, NULL, PosixRestartReader, NULL) == 0) {
        // Phase 1: SA_RESTART on blocked pipe read.
        for (int ms = 0; ms < 2000 && posix_restart_phase != 1; ++ms) {
            nanosleep(&tick, NULL);
        }
        nanosleep(&settle, NULL);
        pthread_kill(posix_restart_reader_thread, SIGUSR1);
        for (int ms = 0; ms < 2000 && posix_restart_handled == 0; ++ms) {
            nanosleep(&tick, NULL);
        }
        const char payload = 'x';
        const bool sent = write(posix_restart_fds[1], &payload, 1u) == 1;
        for (int ms = 0; ms < 2000 && posix_restart_rc[0] == -99; ++ms) {
            nanosleep(&tick, NULL);
        }
        seen.restart_handled = (uint32_t)posix_restart_handled;
        seen.restart_read_rc = posix_restart_rc[0];
        seen.restart_byte_ok = sent && posix_restart_byte == 'x';

        // Phase 2: without SA_RESTART, read returns -1 with EINTR.
        posix_restart_phase = 0;
        for (int ms = 0; ms < 2000 && posix_restart_phase != 2; ++ms) {
            nanosleep(&tick, NULL);
        }
        nanosleep(&settle, NULL);
        pthread_kill(posix_restart_reader_thread, SIGUSR2);
        for (int ms = 0; ms < 2000 && posix_restart_rc[1] == -99; ++ms) {
            nanosleep(&tick, NULL);
        }
        seen.eintr_handled = (uint32_t)posix_eintr_handled;
        seen.eintr_read_rc = posix_restart_rc[1];
        seen.eintr_errno_eintr = (posix_restart_err[1] == EINTR);
        posix_restart_phase = 0;
        pthread_join(reader, NULL);
    }

    // Phase 3: nanosleep never restarts even with SA_RESTART.
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = PosixSleepUsr1;
    sa.sa_flags = SA_RESTART;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR1, &sa, NULL);
    posix_restart_sleeper_thread = pthread_self();
    pthread_t alarm_thread;
    if (pthread_create(&alarm_thread, NULL, PosixSleepAlarm, NULL) == 0) {
        const struct timespec req = { 2, 0 };
        struct timespec rem = { 0, 0 };
        errno = 0;
        seen.sleep_rc = nanosleep(&req, &rem);
        seen.sleep_errno_eintr = (errno == EINTR);
        seen.sleep_handled = (uint32_t)posix_sleep_handled;
        seen.sleep_req_ns = (int64_t)req.tv_sec * 1000000000LL + (int64_t)req.tv_nsec;
        seen.sleep_rem_ns = (int64_t)rem.tv_sec * 1000000000LL + (int64_t)rem.tv_nsec;
        pthread_join(alarm_thread, NULL);
    }

    close(posix_restart_fds[0]);
    close(posix_restart_fds[1]);
    sigaction(SIGUSR1, &old_usr1, NULL);
    sigaction(SIGUSR2, &old_usr2, NULL);
    sigprocmask(SIG_SETMASK, &old_mask, NULL);

    char said[192];
    const bool passed = PosixJudgeRestart(&seen, said, sizeof(said));
    CHECK_TRUE(SYSTEM, NAME, CHECK_EXACT, passed, "%s", said);
}

#else

static void PosixSignals(void) {
    ReportSkip(SYSTEM,
               "POSIX signals deliver SA_SIGINFO, queue under sigprocmask, reset on SA_RESETHAND "
               "and target a thread via pthread_kill",
               REPORT_REASON_UNAVAILABLE, "this C library lacks POSIX sigaction/SA_SIGINFO");
}

static void PosixSigSuspend(void) {
    ReportSkip(SYSTEM,
               "sigsuspend returns EINTR with the signal mask restored and leaves subsequent poll "
               "clean",
               REPORT_REASON_UNAVAILABLE, "this C library lacks POSIX sigsuspend/poll");
}

static void PosixRestart(void) {
    ReportSkip(SYSTEM,
               "SA_RESTART restarts a blocked pipe read, a plain handler yields EINTR, and "
               "nanosleep always returns EINTR with time remaining",
               REPORT_REASON_UNAVAILABLE, "this C library lacks POSIX SA_RESTART/pipe");
}

#endif

#if LIBC_POSIX_FS

static void PosixFsDevices(void) {
    static const char *const NAME =
        "POSIX file I/O (open, write, lseek, read, fstat, stat, unlink), /dev/zero and /dev/null "
        "behave as specified";
    if (!ReportStart(SYSTEM, NAME)) {
        return;
    }
    const char *dir = getenv("TMPDIR");
    if (dir == NULL || dir[0] == '\0') {
        dir = "/tmp";
    }
    char path[256];
    snprintf(path, sizeof(path), "%s/amberlith-posix-fs-%lu.tmp", dir, (unsigned long)getpid());

    static const char PAYLOAD[] = "isolated posix filesystem\n";
    const int64_t payload_len = (int64_t)(sizeof(PAYLOAD) - 1u);
    PosixFsSeen seen = {
        .pid_positive = (getpid() > 0),
        .payload_len = payload_len,
        .write_rc = -1,
        .lseek_rc = -1,
        .read_rc = -1,
        .fstat_size = -1,
        .stat_size = -1,
        .unlink_rc = -1,
        .zero_expected = 64,
        .zero_read_rc = -1,
        .null_write_rc = -1,
        .null_read_rc = -1,
    };

    const int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) {
        ReportSkip(SYSTEM, NAME, REPORT_REASON_UNAVAILABLE,
                   "cannot open temporary file in TMPDIR or /tmp");
        return;
    }
    char buf[64];
    seen.write_rc = (int64_t)write(fd, PAYLOAD, (size_t)payload_len);
    seen.lseek_rc = (int64_t)lseek(fd, 0, SEEK_SET);
    seen.read_rc = (int64_t)read(fd, buf, sizeof(buf));
    seen.payload_match = (seen.read_rc == payload_len && memcmp(buf, PAYLOAD, (size_t)payload_len) == 0);
    struct stat st;
    if (fstat(fd, &st) == 0) {
        seen.fstat_size = (int64_t)st.st_size;
    }
    close(fd);
    if (stat(path, &st) == 0) {
        seen.stat_size = (int64_t)st.st_size;
    }
    seen.unlink_rc = unlink(path);

    const int zfd = open("/dev/zero", O_RDONLY);
    if (zfd < 0) {
        ReportSkip(SYSTEM, NAME, REPORT_REASON_UNAVAILABLE, "/dev/zero is unavailable");
        return;
    }
    memset(buf, 0x5a, sizeof(buf));
    seen.zero_read_rc = (int64_t)read(zfd, buf, (size_t)seen.zero_expected);
    close(zfd);
    bool all_zero = (seen.zero_read_rc == seen.zero_expected);
    for (int64_t i = 0; i < seen.zero_read_rc && all_zero; ++i) {
        if (buf[i] != 0) {
            all_zero = false;
        }
    }
    seen.zero_all_zero = all_zero;

    const int nfd = open("/dev/null", O_RDWR);
    if (nfd < 0) {
        ReportSkip(SYSTEM, NAME, REPORT_REASON_UNAVAILABLE, "/dev/null is unavailable");
        return;
    }
    seen.null_write_rc = (int64_t)write(nfd, PAYLOAD, (size_t)payload_len);
    seen.null_read_rc = (int64_t)read(nfd, buf, sizeof(buf));
    close(nfd);

    char said[192];
    const bool passed = PosixJudgeFs(&seen, said, sizeof(said));
    CHECK_TRUE(SYSTEM, NAME, CHECK_EXACT, passed, "%s", said);
}

#else

static void PosixFsDevices(void) {
    ReportSkip(SYSTEM,
               "POSIX file I/O (open, write, lseek, read, fstat, stat, unlink), /dev/zero and "
               "/dev/null behave as specified",
               REPORT_REASON_UNAVAILABLE, "this C library lacks POSIX <fcntl.h>/<sys/stat.h>");
}

#endif

#if LIBC_ATOMICS

#define LITMUS_RUN_ITERATIONS 2000u

static struct {
    LitmusTest test;
    unsigned threads;
    unsigned iterations;
    _Atomic uint32_t x;
    _Atomic uint32_t y;
    uint32_t seen[3][2];
    _Atomic uint32_t arrive;
    _Atomic uint32_t sense;
    uint32_t phase[3];
    LitmusResult result;
} litmus_state;

/// Three threads that only spin stand still for ever on a system that runs two at once and never takes the
/// processor from one (the PS3's lv2): after many turns of a wait, a short sleep lets the third run.
static void LitmusGiveWay(uint32_t spins) {
    if ((spins & 0x3FFFu) == 0u) {
        const struct timespec moment = { 0, 1000L };
        nanosleep(&moment, NULL);
    }
}

static void LitmusSync(unsigned tid) {
    const uint32_t mine = litmus_state.phase[tid] ^ 1u;
    litmus_state.phase[tid] = mine;
    if (atomic_fetch_add_explicit(&litmus_state.arrive, 1u, memory_order_seq_cst) + 1u ==
        litmus_state.threads) {
        atomic_store_explicit(&litmus_state.arrive, 0u, memory_order_relaxed);
        atomic_store_explicit(&litmus_state.sense, mine, memory_order_seq_cst);
    } else {
        for (uint32_t spins = 1u; atomic_load_explicit(&litmus_state.sense, memory_order_seq_cst) != mine; ++spins) {
            LitmusGiveWay(spins);
        }
    }
}

static void LitmusBody(unsigned tid) {
    switch (litmus_state.test) {
        case LITMUS_SB:
            if (tid == 0u) {
                atomic_store_explicit(&litmus_state.x, 1u, memory_order_relaxed);
                atomic_thread_fence(memory_order_seq_cst);
                litmus_state.seen[0][0] =
                    atomic_load_explicit(&litmus_state.y, memory_order_relaxed);
            } else {
                atomic_store_explicit(&litmus_state.y, 1u, memory_order_relaxed);
                atomic_thread_fence(memory_order_seq_cst);
                litmus_state.seen[1][0] =
                    atomic_load_explicit(&litmus_state.x, memory_order_relaxed);
            }
            break;
        case LITMUS_MP:
            if (tid == 0u) {
                atomic_store_explicit(&litmus_state.x, 1u, memory_order_relaxed);
                atomic_thread_fence(memory_order_seq_cst);
                atomic_store_explicit(&litmus_state.y, 1u, memory_order_relaxed);
            } else {
                litmus_state.seen[1][0] =
                    atomic_load_explicit(&litmus_state.y, memory_order_relaxed);
                atomic_thread_fence(memory_order_seq_cst);
                litmus_state.seen[1][1] =
                    atomic_load_explicit(&litmus_state.x, memory_order_relaxed);
            }
            break;
        case LITMUS_MP_REL_ACQ:
            if (tid == 0u) {
                atomic_store_explicit(&litmus_state.x, 1u, memory_order_release);
                atomic_store_explicit(&litmus_state.y, 1u, memory_order_release);
            } else {
                litmus_state.seen[1][0] =
                    atomic_load_explicit(&litmus_state.y, memory_order_acquire);
                litmus_state.seen[1][1] =
                    atomic_load_explicit(&litmus_state.x, memory_order_acquire);
            }
            break;
        case LITMUS_MP_HALF:
            if (tid == 0u) {
                atomic_store_explicit(&litmus_state.x, 1u, memory_order_relaxed);
                atomic_thread_fence(memory_order_release);
                atomic_store_explicit(&litmus_state.y, 1u, memory_order_relaxed);
            } else {
                litmus_state.seen[1][0] =
                    atomic_load_explicit(&litmus_state.y, memory_order_relaxed);
                atomic_thread_fence(memory_order_acquire);
                litmus_state.seen[1][1] =
                    atomic_load_explicit(&litmus_state.x, memory_order_relaxed);
            }
            break;
        case LITMUS_WRC:
            if (tid == 0u) {
                atomic_store_explicit(&litmus_state.x, 1u, memory_order_relaxed);
            } else if (tid == 1u) {
                litmus_state.seen[1][0] =
                    atomic_load_explicit(&litmus_state.x, memory_order_relaxed);
                atomic_thread_fence(memory_order_seq_cst);
                atomic_store_explicit(&litmus_state.y, 1u, memory_order_relaxed);
            } else {
                litmus_state.seen[2][0] =
                    atomic_load_explicit(&litmus_state.y, memory_order_relaxed);
                atomic_thread_fence(memory_order_seq_cst);
                litmus_state.seen[2][1] =
                    atomic_load_explicit(&litmus_state.x, memory_order_relaxed);
            }
            break;
        case LITMUS_SPIN:
            if (tid == 0u) {
                for (volatile uint32_t delay = 0u; delay < 2000u; ++delay) {
                }
                atomic_store_explicit(&litmus_state.x, 1u, memory_order_relaxed);
                atomic_thread_fence(memory_order_seq_cst);
            } else {
                for (uint32_t spins = 1u; atomic_load_explicit(&litmus_state.x, memory_order_relaxed) == 0u; ++spins) {
                    LitmusGiveWay(spins);
                }
                litmus_state.seen[1][0] = 1u;
            }
            break;
        case LITMUS_TEST_COUNT:
            break;
    }
}

static void LitmusCollect(void) {
    uint32_t values[3] = { 0u, 0u, 0u };
    switch (litmus_state.test) {
        case LITMUS_SB:
            values[0] = litmus_state.seen[0][0];
            values[1] = litmus_state.seen[1][0];
            LitmusTally(&litmus_state.result, values, 2u);
            break;
        case LITMUS_MP:
        case LITMUS_MP_REL_ACQ:
        case LITMUS_MP_HALF:
            values[0] = litmus_state.seen[1][0];
            values[1] = litmus_state.seen[1][1];
            LitmusTally(&litmus_state.result, values, 2u);
            break;
        case LITMUS_WRC:
            values[0] = litmus_state.seen[1][0];
            values[1] = litmus_state.seen[2][0];
            values[2] = litmus_state.seen[2][1];
            LitmusTally(&litmus_state.result, values, 3u);
            break;
        case LITMUS_SPIN:
            values[0] = litmus_state.seen[1][0];
            LitmusTally(&litmus_state.result, values, 1u);
            break;
        case LITMUS_TEST_COUNT:
            break;
    }
}

static void *LitmusWorker(void *argument) {
    const unsigned tid = (unsigned)(uintptr_t)argument;
    for (unsigned i = 0u; i < litmus_state.iterations; ++i) {
        LitmusSync(tid);
        LitmusBody(tid);
        LitmusSync(tid);
        if (tid == 0u) {
            LitmusCollect();
            atomic_store_explicit(&litmus_state.x, 0u, memory_order_relaxed);
            atomic_store_explicit(&litmus_state.y, 0u, memory_order_relaxed);
        }
    }
    return NULL;
}

static void RunOneLitmus(LitmusTest test, const char *name) {
    if (!ReportStart(SYSTEM, name)) {
        return;
    }
    memset(&litmus_state, 0, sizeof(litmus_state));
    litmus_state.test = test;
    litmus_state.threads = (test == LITMUS_WRC) ? 3u : 2u;
    litmus_state.iterations = (test == LITMUS_SPIN) ? 1u : LITMUS_RUN_ITERATIONS;
    litmus_state.result.test = test;
    atomic_init(&litmus_state.x, 0u);
    atomic_init(&litmus_state.y, 0u);
    atomic_init(&litmus_state.arrive, 0u);
    atomic_init(&litmus_state.sense, 0u);

    pthread_t workers[2];
    unsigned made = 0u;
    for (unsigned t = 1u; t < litmus_state.threads; ++t) {
        if (pthread_create(&workers[made], NULL, LitmusWorker, (void *)(uintptr_t)t) != 0) {
            break;
        }
        ++made;
    }
    if (made + 1u != litmus_state.threads) {
        // Cannot complete without all worker threads; skip as unavailable.
        ReportSkip(SYSTEM, name, REPORT_REASON_UNAVAILABLE,
                   "pthread_create could not spawn all litmus threads");
        return;
    }
    LitmusWorker((void *)(uintptr_t)0u);
    for (unsigned i = 0u; i < made; ++i) {
        pthread_join(workers[i], NULL);
    }

    char said[192];
    const bool passed = LitmusJudge(&litmus_state.result, said, sizeof(said));
    CHECK_TRUE(SYSTEM, name, CHECK_EXACT, passed, "%s", said);
}

#else

static void RunOneLitmus(LitmusTest test, const char *name) {
    (void)test;
    ReportSkip(SYSTEM, name, REPORT_REASON_UNAVAILABLE,
               "this C library or compiler lacks <stdatomic.h>");
}

#endif

static void RunLitmusCases(void) {
    RunOneLitmus(LITMUS_SB,
                 "memory model: store buffering (SB) forbids both threads reading zero across "
                 "seq_cst fences");
    RunOneLitmus(LITMUS_MP,
                 "memory model: message passing (MP) forbids seeing the flag without the payload "
                 "across seq_cst fences");
    RunOneLitmus(LITMUS_MP_REL_ACQ,
                 "memory model: message passing (MP) forbids seeing the flag without the payload "
                 "with release-acquire atomics");
    RunOneLitmus(LITMUS_MP_HALF,
                 "memory model: message passing (MP) forbids seeing the flag without the payload "
                 "across release and acquire fences");
    RunOneLitmus(LITMUS_WRC,
                 "memory model: weak read coherence (WRC) forbids non-multi-copy-atomic "
                 "observation across three threads");
    RunOneLitmus(LITMUS_SPIN,
                 "memory model: a relaxed spin load observes a concurrent flag store");
}

void RunSystem(void) {
    Threads();
    Clock();
    CondWaitAndBroadcast();
    PosixSignals();
    PosixSigSuspend();
    PosixRestart();
    PosixFsDevices();
    RunLitmusCases();
}

// ---- socket: the network stack on loopback ----

static const char *const SOCKET = "socket";
static const char *const SOCKET_TCP = "a TCP socket listens on loopback, connects and echoes";
static const char *const SOCKET_UDP = "a UDP datagram goes over loopback and comes back";
static const char *const SOCKET_REFUSED = "a connection to a closed loopback port is refused";

#if LIBC_SOCKETS

/// A socket bound to 127.0.0.1 on a port the stack picks, and that port; -1 when it fails, with
/// the call that did in @p why.
static int BindLoopback(int type, struct sockaddr_in *address, char *why, size_t why_size) {
    const int s = socket(AF_INET, type, 0);
    if (s < 0) {
        snprintf(why, why_size, "socket failed with errno %d", errno);
        return -1;
    }
    memset(address, 0, sizeof(*address));
    address->sin_family = AF_INET;
    // 127.0.0.1 by its number: the console's newlib names no INADDR_LOOPBACK.
    address->sin_addr.s_addr = htonl(0x7f000001u);
    address->sin_port = 0;
    socklen_t length = sizeof(*address);
    if (bind(s, (struct sockaddr *)address, sizeof(*address)) != 0 ||
        getsockname(s, (struct sockaddr *)address, &length) != 0) {
        snprintf(why, why_size, "bind or getsockname on 127.0.0.1 failed with errno %d", errno);
        close(s);
        return -1;
    }
    return s;
}

static void TcpEcho(void) {
    const char *const NAME = SOCKET_TCP;
    if (!ReportStart(SOCKET, NAME)) {
        return;
    }
    char why[128] = "";
    struct sockaddr_in address;
    const int server = BindLoopback(SOCK_STREAM, &address, why, sizeof(why));
    int client = -1, accepted = -1;
    char echoed[8] = "";
    if (server >= 0 && listen(server, 1) != 0) {
        snprintf(why, sizeof(why), "listen failed with errno %d", errno);
    } else if (server >= 0) {
        // One thread: the stack completes the handshake into the backlog before accept takes it.
        client = socket(AF_INET, SOCK_STREAM, 0);
        if (client < 0 || connect(client, (struct sockaddr *)&address, sizeof(address)) != 0) {
            snprintf(why, sizeof(why), "connect to 127.0.0.1:%u failed with errno %d",
                     (unsigned)ntohs(address.sin_port), errno);
        } else if ((accepted = accept(server, NULL, NULL)) < 0) {
            snprintf(why, sizeof(why), "accept failed with errno %d", errno);
        } else {
            char got[8] = "";
            const ssize_t sent = send(client, "probe", 5, 0);
            const ssize_t read = recv(accepted, got, sizeof(got) - 1u, 0);
            const ssize_t back = read > 0 ? send(accepted, got, (size_t)read, 0) : -1;
            const ssize_t returned = recv(client, echoed, sizeof(echoed) - 1u, 0);
            if (sent != 5 || read != 5 || back != 5 || returned != 5) {
                snprintf(why, sizeof(why),
                         "send gave %ld, the server's recv %ld, its send %ld, the client's recv %ld; "
                         "expected 5 each",
                         (long)sent, (long)read, (long)back, (long)returned);
            }
        }
    }
    const int opened[3] = { accepted, client, server };
    for (size_t i = 0; i < 3u; ++i) {
        if (opened[i] >= 0) {
            close(opened[i]);
        }
    }
    CHECK_TRUE(SOCKET, NAME, CHECK_EXACT, why[0] == '\0' && strcmp(echoed, "probe") == 0,
               "%s%sthe client read back \"%s\", expected \"probe\"", why, why[0] ? "; " : "",
               echoed);
}

static void UdpEcho(void) {
    const char *const NAME = SOCKET_UDP;
    if (!ReportStart(SOCKET, NAME)) {
        return;
    }
    // Room for the failure's four counts at their widest, which 128 bytes cut
    char why[192] = "";
    struct sockaddr_in to, from;
    const int a = BindLoopback(SOCK_DGRAM, &to, why, sizeof(why));
    const int b = a >= 0 ? BindLoopback(SOCK_DGRAM, &from, why, sizeof(why)) : -1;
    char got[8] = "";
    char back[8] = "";
    if (a >= 0 && b >= 0) {
        struct sockaddr_in sender;
        socklen_t length = sizeof(sender);
        const ssize_t sent = sendto(b, "probe", 5, 0, (struct sockaddr *)&to, sizeof(to));
        const ssize_t read =
            recvfrom(a, got, sizeof(got) - 1u, 0, (struct sockaddr *)&sender, &length);
        const ssize_t answered =
            read > 0 ? sendto(a, got, (size_t)read, 0, (struct sockaddr *)&sender, length) : -1;
        const ssize_t returned = recv(b, back, sizeof(back) - 1u, 0);
        if (sent != 5 || read != 5 || answered != 5 || returned != 5 ||
            sender.sin_port != from.sin_port) {
            snprintf(why, sizeof(why),
                     "sendto gave %ld, recvfrom %ld from port %u (the sender is %u), the answer "
                     "%ld, the recv %ld; expected 5 each",
                     (long)sent, (long)read, (unsigned)ntohs(sender.sin_port),
                     (unsigned)ntohs(from.sin_port), (long)answered, (long)returned);
        }
    }
    if (a >= 0) {
        close(a);
    }
    if (b >= 0) {
        close(b);
    }
    CHECK_TRUE(SOCKET, NAME, CHECK_EXACT, why[0] == '\0' && strcmp(back, "probe") == 0,
               "%s%sthe sender read back \"%s\", expected \"probe\"", why, why[0] ? "; " : "",
               back);
}

static void Refused(void) {
    const char *const NAME = SOCKET_REFUSED;
    if (!ReportStart(SOCKET, NAME)) {
        return;
    }
    // A port the stack just gave out and took back: nothing listens there.
    char why[128] = "";
    struct sockaddr_in address;
    const int taken = BindLoopback(SOCK_STREAM, &address, why, sizeof(why));
    int result = 0, error = 0;
    if (taken >= 0) {
        close(taken);
        const int s = socket(AF_INET, SOCK_STREAM, 0);
        errno = 0;
        result = s >= 0 ? connect(s, (struct sockaddr *)&address, sizeof(address)) : -2;
        error = errno;
        if (s >= 0) {
            close(s);
        }
    }
    CHECK_TRUE(SOCKET, NAME, CHECK_EXACT, why[0] == '\0' && result == -1 && error == ECONNREFUSED,
               "%s%sconnect returned %d with errno %d, expected -1 with ECONNREFUSED (%d)", why,
               why[0] ? "; " : "", result, error, ECONNREFUSED);
}

bool SocketStreamsRefused(char *why, size_t why_size) {
    errno = 0;
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    const int error = s < 0 ? (errno != 0 ? errno : -1) : 0;
    if (s >= 0) {
        close(s);
    }
    char network_off[160] = "";
    if (error != 0) {
        PlatformNetworkOff(network_off, sizeof(network_off));
    }
    return NetStreamsSkip(why, why_size, error, error > 0 ? strerror(error) : "", network_off);
}

void RunSocket(void) {
    if (!PlatformSocketsOpen()) {
        const char *const names[] = { SOCKET_TCP, SOCKET_UDP, SOCKET_REFUSED };
        for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
            ReportSkip(SOCKET, names[i], REPORT_REASON_UNAVAILABLE, PlatformError());
        }
        return;
    }
    // A machine whose network is off may refuse every stream socket, loopback's too, as Eden
    // does in its flight mode, its default: the stream cases say so rather than fail on it.
    char streams_why[REPORT_KEPT_DETAIL];
    const bool streams_refused = SocketStreamsRefused(streams_why, sizeof(streams_why));
    if (streams_refused) {
        ReportSkip(SOCKET, SOCKET_TCP, REPORT_REASON_UNAVAILABLE, streams_why);
    } else {
        TcpEcho();
    }
    UdpEcho();
    if (streams_refused) {
        ReportSkip(SOCKET, SOCKET_REFUSED, REPORT_REASON_UNAVAILABLE, streams_why);
    } else {
        Refused();
    }
    PlatformSocketsClose();
}

#else

void RunSocket(void) {
    const char *const names[] = { SOCKET_TCP, SOCKET_UDP, SOCKET_REFUSED };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        ReportSkip(SOCKET, names[i], REPORT_REASON_UNAVAILABLE,
                   "this machine's C library has no sockets: it lacks <sys/socket.h>");
    }
}

#endif
