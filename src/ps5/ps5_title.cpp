/**
 * @file    platform/ps5_title.cpp
 * @brief   PlayStation 5 homebrew title setup, adapted from re:Blue PS5
 *          (ps5/licenses/reblue-BSD-3-Clause.txt).
 *
 * Everything here runs from the first static constructor, before the SDK's
 * main: standard error to klog, the IEEE floating-point state other x86-64
 * systems start in (a title starts with flush-to-zero and denormals-are-zero,
 * and the platform's pthread_create copies the creator's state to each
 * thread), the working directory set to the title folder, and the
 * ps5-env.txt switches (a title gets no environment).
 *
 * /app0/boot.txt records each step and any early crash (signal, rip, stack)
 * before the runtime's own log exists.
 *
 * @license BSD 3-Clause License
 */
#include <rex/platform.h>

#if REX_PLATFORM_PS5

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <typeinfo>

#include <fcntl.h>
#include <unistd.h>

#include <ps5platform/fp.h>
#include <ps5platform/klog.h>

#include "../problem_notes.h"
#include "last_run.h"
#include "ps5_title.h"

extern "C" int sceSystemServiceHideSplashScreen(void);
extern "C" int sceSystemServiceLoadExec(const char *path, const char *const *argv);
extern "C" int sceKernelUsleep(uint32_t microseconds);
extern "C" int sceKernelDebugOutText(int channel, const char *text);

// The program's first byte in memory, and the end of its code (the section with the recompiled game). From the linker.
extern "C" __attribute__((visibility("hidden"))) const char __ehdr_start[];
extern "C" __attribute__((visibility("hidden"))) const char __stop_rexguest[];

namespace ghwor::performance_panel {
bool Restarting();
}

namespace ghwor::ps5 {

// One line to /app0/boot.txt (opened afresh by the first line of a run,
// written through and closed each time, so it survives a crash) and to klog.
// Safe before main and before the runtime's log exists.
void Breadcrumb(const char *line) {
  static bool started = false;
  if (!started)
    KeepLastRun();
  const int flags = O_WRONLY | O_CREAT | (started ? O_APPEND : O_TRUNC);
  started = true;
  const int fd = open("/app0/boot.txt", flags, 0666);
  if (fd >= 0) {
    (void)write(fd, line, std::strlen(line));
    (void)write(fd, "\n", 1);
    (void)close(fd);
  }
  char text[512] = "[GHWoR] ";
  size_t n = 8;
  for (const char *c = line; *c && n + 2 < sizeof(text); ++c)
    text[n++] = *c;
  text[n++] = '\n';
  text[n] = '\0';
  (void)sceKernelDebugOutText(0, text);
}

void WriteActivity() {
  using namespace problem_notes;
  char line[sizeof(g_song) + 8];
  const auto put = [&line](const char *name, uint64_t a, bool two, uint64_t b) {
    char digits[24];
    size_t n = 0;
    const auto text = [&](const char *s) {
      while (*s)
        line[n++] = *s++;
    };
    const auto number = [&](uint64_t value) {
      size_t at = sizeof(digits);
      digits[--at] = '\0';
      do {
        digits[--at] = char('0' + value % 10);
      } while (value /= 10);
      text(digits + at);
    };
    text(name);
    number(a);
    if (two) {
      text(" ");
      number(b);
    }
    line[n] = '\0';
    Breadcrumb(line);
  };
  put("ran: ", Second(), false, 0);
  const uint32_t count = g_did_count.load(std::memory_order_acquire);
  for (uint32_t i = count > kKept ? count - uint32_t(kKept) : 0; i < count; ++i) {
    const uint32_t did = g_did[i % kKept].load(std::memory_order_relaxed);
    put("did: ", did >> 24, true, did & 0xFFFFFF);
  }
  if (g_song[0]) {
    std::memcpy(line, "song: ", 6);
    std::memcpy(line + 6, g_song, sizeof(g_song));
    line[6 + sizeof(g_song) - 1] = '\0';
    Breadcrumb(line);
  }
}

[[noreturn]] void ExitTitle(int status) {
  // The start screen's other frame rate (src/performance_panel.cpp): the same end, and the shell starts the program again.
  if (performance_panel::Restarting()) {
    Breadcrumb("exit: status 0, to start again");
    std::fflush(nullptr);
    const int error = sceSystemServiceLoadExec("/app0/eboot.bin", nullptr);
    char refused[64];
    std::snprintf(refused, sizeof(refused), "exit: not started again (0x%08x)", unsigned(error));
    Breadcrumb(refused);
  }
  char note[48];
  std::snprintf(note, sizeof(note), "exit: status %d", status);
  Breadcrumb(note); // the next start reads it (last_run.h)
  std::fprintf(stderr, "exit status %d: asking the shell to close the title\n", status);
  std::fflush(nullptr);
  (void)sceSystemServiceLoadExec("exit", nullptr);
  for (;;)
    sceKernelUsleep(100000);
}

void ReadEnvFile(const char *path, bool replace) {
  FILE *env = std::fopen(path, "r");
  if (!env) {
    if (replace)
      Breadcrumb("main: no ps5-env.txt");
    return;
  }
  char line[512];
  while (std::fgets(line, sizeof(line), env)) {
    line[std::strcspn(line, "\r\n")] = '\0';
    char *equals = std::strchr(line, '=');
    if (line[0] == '#' || !equals)
      continue;
    *equals = '\0';
    setenv(line, equals + 1, replace ? 1 : 0);
    char crumb[600];
    std::snprintf(crumb, sizeof(crumb), "main: ps5-env.txt %s=%s", line, equals + 1);
    Breadcrumb(crumb);
  }
  std::fclose(env);
}

namespace {

void InitializeTitle() {
  Breadcrumb("title: started");
  (void)ps5_klog_capture_stderr("[GHWoR] ");
  Breadcrumb("title: stderr to klog");
  ps5_fp_ieee();
  {
    // A title may not chdir on the console (EPERM); every path the title
    // opens is absolute under /app0, so only a different failure is news.
    const int rc = chdir("/app0");
    if (rc != 0 && errno != EPERM) {
      char line[96];
      std::snprintf(line, sizeof(line), "title: chdir /app0 failed, errno=%d", errno);
      Breadcrumb(line);
    }
  }
  (void)sceSystemServiceHideSplashScreen();
  Breadcrumb("title: splash hidden");
  // For anything that asks. The player's saves, settings and caches have a place
  // of their own (src/player_data.h), chosen in main.
  setenv("HOME", "/app0", 0);
  ReadEnvFile("/app0/ps5-env.txt", true);
}

constexpr int kFatalSignals[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGSYS, SIGABRT, SIGTRAP};

// A line made without the C library's formatting, which a signal handler may not use.
class CrashLine {
 public:
  CrashLine &Add(const char *text) {
    while (*text && n_ + 1 < sizeof(text_))
      text_[n_++] = *text++;
    return *this;
  }
  CrashLine &Dec(uint64_t value) { return Number(value, 10); }
  CrashLine &Hex(uint64_t value) { return Add("0x").Number(value, 16); }
  void Write() {
    text_[n_] = '\0';
    Breadcrumb(text_);
    n_ = 0;
  }

 private:
  CrashLine &Number(uint64_t value, unsigned base) {
    char digits[24];
    size_t at = sizeof(digits);
    digits[--at] = '\0';
    do {
      digits[--at] = "0123456789abcdef"[value % base];
      value /= base;
    } while (value);
    return Add(digits + at);
  }
  char text_[256];
  size_t n_ = 0;
};

// Before the runtime installs its own handlers (guest MMIO and SEH), and as
// the fallback after them: where the title died, in boot.txt. The next start
// makes a problem report of it (src/problem_report.cpp reads these lines).
void EarlyCrash(int signal, siginfo_t *info, void *context) {
  const auto *uc = static_cast<const ucontext_t *>(context);
  const uintptr_t base = reinterpret_cast<uintptr_t>(__ehdr_start);
  const uintptr_t end = reinterpret_cast<uintptr_t>(__stop_rexguest); // the game's own code is the program's last
  CrashLine line;
  line.Add("CRASH signal=").Dec(uint64_t(signal)).Add(" code=").Dec(uint64_t(info ? unsigned(info->si_code) & 0xFFFFFF : 0));
  line.Add(" addr=").Hex(reinterpret_cast<uintptr_t>(info ? info->si_addr : nullptr));
  line.Add(" rip=").Hex(uint64_t(uc->uc_mcontext.mc_rip)).Add(" rsp=").Hex(uint64_t(uc->uc_mcontext.mc_rsp));
  line.Add(" anchor(Breadcrumb)=").Hex(reinterpret_cast<uintptr_t>(&Breadcrumb)).Add(" base=").Hex(base).Add(" end=").Hex(end).Write();
  WriteActivity();
  // Last, for the stack may end before that many words.
  const auto *stack = reinterpret_cast<const uintptr_t *>(uc->uc_mcontext.mc_rsp);
  int found = 0;
  for (unsigned i = 0; i < 512 && found < 24; ++i) {
    const uintptr_t value = stack[i];
    if (value > base && value < end) {
      line.Add("  stack[").Dec(i).Add("]=").Hex(value).Write();
      ++found;
    }
  }
  struct sigaction fallback{};
  fallback.sa_handler = SIG_DFL;
  sigaction(signal, &fallback, nullptr);
}

// An uncaught exception ends in abort(); name it first.
[[noreturn]] void Terminate() {
  char line[400];
  const char *what = "no exception";
  const char *type = "";
  if (auto current = std::current_exception()) {
    try {
      std::rethrow_exception(current);
    } catch (const std::exception &e) {
      what = e.what();
      type = typeid(e).name();
    } catch (...) {
      what = "non-std exception";
    }
  }
  std::snprintf(line, sizeof(line), "TERMINATE: uncaught %s: %s", type, what);
  Breadcrumb(line);
  std::abort();
}

} // namespace
} // namespace ghwor::ps5

__attribute__((constructor(101))) static void GhworFirstConstructor() {
  ghwor::ps5::Breadcrumb("title loaded: static constructors running");
  std::set_terminate(ghwor::ps5::Terminate);
  struct sigaction action{};
  action.sa_sigaction = ghwor::ps5::EarlyCrash;
  action.sa_flags = SA_SIGINFO | SA_ONSTACK;
  sigemptyset(&action.sa_mask);
  for (int signal : ghwor::ps5::kFatalSignals)
    sigaction(signal, &action, nullptr);
  ghwor::ps5::InitializeTitle();
}

// The CRT (PS5_Vulkan's app_crt.cpp) calls this after main returns.
extern "C" void catchReturnFromMain(int status) {
  ghwor::ps5::ExitTitle(status);
}

// ps5/link-title.sh links with --wrap=exit --wrap=_exit --wrap=_Exit, so a quit
// from deep inside the runtime (or SDL, or a library) takes the same way out.
extern "C" [[noreturn]] void __wrap_exit(int status) {
  ghwor::ps5::ExitTitle(status);
}
extern "C" [[noreturn]] void __wrap__exit(int status) {
  ghwor::ps5::ExitTitle(status);
}
extern "C" [[noreturn]] void __wrap__Exit(int status) {
  ghwor::ps5::ExitTitle(status);
}

#endif // REX_PLATFORM_PS5
