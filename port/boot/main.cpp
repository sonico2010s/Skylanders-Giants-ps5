// First start of the game on the console: picture to the TV, sound and the
// DualSense.
// It loads default.xex, runs the game's code and writes to /app0/rex.log how
// far it gets.
#include "giantsrecomp_init.h"
#include "localization.h"
#include "ps5_audio.h"
#include "ps5_home.h"
#include "ps5_missing.h"
#include "ps5_menu.h"
#include "ps5_notice.h"
#include "ps5_pad.h"
#include "ps5_portal.h"
#include "ps5_trophies.h"

#include <rex/cvar.h>
#include <rex/exception_handler.h>
#include <rex/graphics/vulkan/graphics_system.h>
#include <rex/input/input_system.h>
#include <rex/kernel/init.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/ui/presenter.h>
#include <rex/ui/surface_display.h>
#include <rex/chrono/clock.h>
#include <rex/system/xmemory.h>
#include <rex/system/kernel_state.h>
#include <rex/system/user_module.h>
#include <rex/system/xthread.h>

#include <ps5platform/klog.h>
#if defined(__PROSPERO__)
#include <ps5platform/kernel.h>
#endif

#include <atomic>
#include <csignal>
#include <pthread.h>
#if defined(__PROSPERO__)
#include <pthread_np.h>
#endif
#include <ucontext.h>

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fcntl.h>
#include <filesystem>
#include <thread>
#include <unistd.h>

extern "C" int rex_boot();
#if defined(__PROSPERO__)
extern "C" int sceSystemServiceHideSplashScreen();
extern "C" int sceSystemServiceParamGetInt(int param, int* value);
#endif

namespace {

// language = auto reads the locale from LANG, which the console does not set:
// it is taken from the console's own language.
void locale_from_console() {
#if defined(__PROSPERO__)
  int language = -1;
  if (sceSystemServiceParamGetInt(1, &language) != 0)  // 1: the system language
    return;
  const char* locale = nullptr;
  switch (language) {
    case 2: case 22: locale = "fr_FR"; break;
    case 3: locale = "es_ES"; break;
    case 4: locale = "de_DE"; break;
    case 5: locale = "it_IT"; break;
    case 6: locale = "nl_NL"; break;
    case 7: case 17: locale = "pt_PT"; break;
    case 12: locale = "fi_FI"; break;
    case 13: locale = "sv_SE"; break;
    case 14: locale = "da_DK"; break;
    case 15: locale = "no_NO"; break;
    case 20: locale = "es_MX"; break;
    default: locale = "en_US"; break;
  }
  setenv("LANG", locale, 1);
#endif
}

int boot_fd = -1;
uint8_t* guest_base = nullptr;

// Written straight to the file and to klog, so that it survives a crash.
void say(const char* fmt, ...) {
  char line[512];
  va_list args;
  va_start(args, fmt);
  int n = vsnprintf(line, sizeof(line) - 1, fmt, args);
  va_end(args);
  if (n < 0)
    return;
  n = n > int(sizeof(line)) - 2 ? int(sizeof(line)) - 2 : n;
  line[n] = '\n';
  line[n + 1] = 0;
  sceKernelDebugOutText(0, "rex-boot: ");
  sceKernelDebugOutText(0, line);
  if (boot_fd >= 0)
    (void)!write(boot_fd, line, n + 1);
}

// Last in the chain: reports a fault nothing else handled and lets it stand.
bool report_fault(rex::arch::Exception* ex, void*) {
  static thread_local bool reporting = false;
  if (reporting)
    return false;
  reporting = true;
  // A guest that keeps faulting would otherwise fill the log.
  static std::atomic<int> reported{0};
  if (reported.fetch_add(1) >= 5) {
    reporting = false;
    return false;
  }
  const uint64_t address =
      ex->code() == rex::arch::Exception::Code::kAccessViolation ? ex->fault_address() : 0;
  const uint64_t base = reinterpret_cast<uint64_t>(guest_base);
  say("FAULT code %d pc %llx address %llx (guest %llx)", int(ex->code()),
      static_cast<unsigned long long>(ex->pc()), static_cast<unsigned long long>(address),
      static_cast<unsigned long long>(address >= base ? address - base : 0));
  say("FAULT code of this program starts near %llx",
      static_cast<unsigned long long>(reinterpret_cast<uint64_t>(&report_fault)));
  rex::FlushLogging();
  reporting = false;
  return false;
}

// An assertion or a library that gives up: note it before the process goes.
void report_abort(int) {
  // Once: a library may raise it over and over.
  static std::atomic<bool> said{false};
  if (!said.exchange(true))
    say("ABORT, see stderr.log");
}

void report_terminate() {
  try {
    if (auto current = std::current_exception())
      std::rethrow_exception(current);
    say("TERMINATE without an exception");
  } catch (const std::exception& e) {
    say("TERMINATE: %s", e.what());
  } catch (...) {
    say("TERMINATE: unknown exception");
  }
  rex::FlushLogging();
  _exit(3);
}

// Where every thread is. A thread interrupted by the signal notes its
// instruction pointer and the words on its stack that point into this program's
// code; the addresses are resolved later against the unstripped executable.
struct StackSample {
  std::atomic<bool> ready{false};
  uint64_t pc = 0;
  int count = 0;
  uint64_t frames[40];
} sample;
uint64_t text_low = 0, text_high = 0;
std::atomic<uint64_t> stack_top{0};

void take_sample(int, siginfo_t*, void* context) {
  auto& m = static_cast<ucontext_t*>(context)->uc_mcontext;
#if defined(__PROSPERO__)
  const uint64_t pc = m.mc_rip, sp = m.mc_rsp;
#else
  const uint64_t pc = m.gregs[REG_RIP], sp = m.gregs[REG_RSP];
#endif
  sample.pc = pc;
  sample.count = 0;
  // Up to the next page boundary and three pages more: deep enough, and the
  // stacks have guard pages well beyond where a waiting thread sits.
  const auto* word = reinterpret_cast<const uint64_t*>((sp + 7) & ~uint64_t(7));
  uint64_t limit = (sp & ~uint64_t(0xFFF)) + 0x4000;
  const uint64_t top = stack_top;
  if (top < limit)
    limit = top;
  const auto* end = reinterpret_cast<const uint64_t*>(limit);
  for (; word < end && sample.count < 40; ++word)
    if (*word > text_low && *word < text_high)
      sample.frames[sample.count++] = *word;
  sample.ready = true;
}

[[maybe_unused]] void dump_threads(rex::system::KernelState* kernel) {
#if defined(__PROSPERO__)
  constexpr int kSignal = SIGEMT;
#else
  constexpr int kSignal = SIGPROF;
#endif
  struct sigaction action = {};
  action.sa_sigaction = take_sample;
  action.sa_flags = SA_SIGINFO | SA_RESTART;
  sigaction(kSignal, &action, nullptr);
  say("threads; rex_boot is at %llx",
      static_cast<unsigned long long>(reinterpret_cast<uint64_t>(&rex_boot)));
  for (auto& thread : kernel->object_table()->GetObjectsByType<rex::system::XThread>()) {
    if (!thread->is_running() || !thread->thread())
      continue;
    sample.ready = false;
    auto handle = reinterpret_cast<pthread_t>(thread->thread()->native_handle());
    // Not past the thread's stack.
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
#if defined(__PROSPERO__)
    int error = pthread_attr_get_np(handle, &attributes);
#else
    int error = pthread_getattr_np(handle, &attributes);
#endif
    void* stack = nullptr;
    size_t size = 0;
    if (!error)
      error = pthread_attr_getstack(&attributes, &stack, &size);
    pthread_attr_destroy(&attributes);
    stack_top = reinterpret_cast<uint64_t>(stack) + size;
    if (!error)
      error = pthread_kill(handle, kSignal);
    for (int i = 0; !error && !sample.ready && i < 200; ++i)
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    if (!sample.ready) {
      say("thread %u '%s': no sample (%d)", thread->thread_id(), thread->name().c_str(), error);
      continue;
    }
    say("thread %u '%s' pc %llx", thread->thread_id(), thread->name().c_str(),
        static_cast<unsigned long long>(sample.pc));
    char line[480];
    int n = 0;
    for (int i = 0; i < sample.count; ++i) {
      n += snprintf(line + n, sizeof(line) - n, " %llx",
                    static_cast<unsigned long long>(sample.frames[i]));
      if (i % 8 == 7 || i == sample.count - 1) {
        say("  stack%s", line);
        n = 0;
      }
    }
  }
}

// The GPU is driven by loads and stores that fault and are emulated from the
// registers of the faulting thread. Tries that on a range nothing uses.
struct MmioProbe {
  volatile uint32_t address = 0, value = 0;
} mmio_probe;

uint32_t probe_read(void*, void*, uint32_t address) {
  return 0x11223344u + (address & 0xFFFF);
}
void probe_write(void*, void*, uint32_t address, uint32_t value) {
  mmio_probe.address = address;
  mmio_probe.value = value;
}

// The game reaches physical memory through 0xE0000000, the GPU through the
// physical mapping: what one writes the other has to find at the same place.
void check_physical(rex::memory::Memory* memory) {
  auto* heap = memory->LookupHeapByType(true, 4096);
  uint32_t address = 0;
  if (!heap || !heap->Alloc(0x2000, 0x1000,
                            rex::memory::kMemoryAllocationReserve |
                                rex::memory::kMemoryAllocationCommit,
                            rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite,
                            false, &address)) {
    say("physical check: no memory");
    return;
  }
  uint8_t* base = guest_base;
  REX_STORE_U32(address + 0x10, 0x12345678u);
  std::atomic_signal_fence(std::memory_order_seq_cst);
  const uint32_t physical = memory->GetPhysicalAddress(address + 0x10);
  const uint32_t seen =
      rex::memory::load_and_swap<uint32_t>(memory->TranslatePhysical(physical));
  say("physical check: guest %08x physical %08x %s", address, physical,
      seen == 0x12345678u ? "same data" : "WRONG data");
  heap->Release(address);
}

}  // namespace

extern "C" int rex_boot() {
  boot_fd = open("/app0/boot.log", O_WRONLY | O_CREAT | O_TRUNC, 0666);
  say("start");
  // Assertions print their text here before they stop the program.
  if (std::freopen("/app0/stderr.log", "w", stderr))
    std::setvbuf(stderr, nullptr, _IONBF, 0);
  std::signal(SIGABRT, report_abort);
  std::set_terminate(report_terminate);
  ps5::ChooseFiguresDir([](const char* line) { say("%s", line); });

  static const char kLog[] = "/app0/rex.log";
  rex::LogConfig log_config;
  log_config.log_file = kLog;
  log_config.default_level = spdlog::level::info;
  log_config.flush_level = spdlog::level::warn;
  rex::InitLogging(log_config);
  say("logging ready");

  const std::filesystem::path game = "/app0/game";
  auto runtime = std::make_unique<rex::Runtime>(game, "/app0/user", "", "/app0/user/cache");
  rex::RuntimeConfig config;
  config.kernel_init = rex::kernel::InitializeKernel;
  // There is no window system: the presenter is given the screen itself, and
  // this thread does the painting a window's thread would do.
  auto graphics = std::make_unique<rex::graphics::vulkan::VulkanGraphicsSystem>();
  static rex::ui::DisplaySurface screen;
  rex::ui::Presenter* presenter = nullptr;
  if (XSUCCEEDED(graphics->SetupPresentation(nullptr)) && graphics->presenter()) {
    presenter = graphics->presenter();
    presenter->ConnectDisplaySurfaceFromUIThread(&screen);
    say("screen: presenter ready");
#if defined(__PROSPERO__)
    // The console keeps the title's start picture over everything until this.
    say("screen: start picture hidden (%d)", sceSystemServiceHideSplashScreen());
#endif
  } else {
    say("screen: no presenter, running without picture");
  }
  // Without the game's files there is nothing to run: say what to do.
  if (!std::filesystem::exists(game / "default.xex")) {
    say("missing /app0/game/default.xex: copy your disc's files into the game folder");
    rex::FlushLogging();
    if (presenter && graphics->provider())
      ps5::ShowMissingGame(*graphics->provider(), *presenter);
    _exit(0);
  }
  // The disc's alchemy.xml, for when it could not be copied over.
#if __has_include("alchemy_xml.inc")
  if (std::filesystem::exists(game / "default.xex") && !std::filesystem::exists(game / "alchemy.xml")) {
    static const char kAlchemy[] =
#include "alchemy_xml.inc"
        ;
    if (FILE* file = fopen((game / "alchemy.xml").c_str(), "wb")) {
      fwrite(kAlchemy, 1, sizeof(kAlchemy) - 1, file);
      fclose(file);
      say("alchemy.xml written to the game folder");
    }
  }
#endif
  // The defaults the desktop build sets for this game (giantsrecomp_app.h):
  // without the first one the GPU leaves textures and draws out.
  // Program defaults: what the player chose in the settings menu wins.
  const std::filesystem::path settings = "/app0/giantsrecomp.toml";
  if (std::filesystem::exists(settings))
    rex::cvar::LoadConfig(settings);
  // The language chosen in the settings menu, as the game reads it (XGetLanguage
  // and, for German, Italian and Spain's Spanish, the region hook).
  locale_from_console();
  giantsrecomp::ApplyLanguageSetting();
  for (const auto& [name, value] : {std::pair{"gpu_allow_invalid_fetch_constants", "true"},
                                    std::pair{"gpu_native_surfaces", "true"},
                                    std::pair{"gpu_native_surfaces_keep", "D0x2->C0x2"},
                                    // Starts at 60; touchpad + R1 goes to 30 and back.
                                    std::pair{"frame_rate_limit", "60"},
                                    // Touchpad + R1 is taken: the settings open with touchpad + L1.
                                    std::pair{"settings_menu_buttons", "back+lb"},
                                    std::pair{"portal_menu_games", "Spyro's Adventure;Giants"},
                                    std::pair{"portal_audio", "off"},
                                    // rex.log: game time against real time, every 5 s.
                                    std::pair{"game_clock_log", "true"}}) {
    if (!rex::cvar::SetFlagAsProgramDefault(name, value))
      say("setting %s left as it is", name);
  }
  // 1x only: 2x and 3x filled the screen with broken pictures on the console,
  // and the larger 3D scene needs Direct3D, so a settings file that asks for
  // them is overruled.
  for (const auto& [name, value] : {std::pair{"resolution_scale", "1"},
                                    std::pair{"draw_resolution_scale_x", "1"},
                                    std::pair{"draw_resolution_scale_y", "1"},
                                    std::pair{"scene_size", ""},
                                    std::pair{"render_target_path_vulkan", ""},
                                    std::pair{"swap_post_effect", "none"}}) {
    if (!rex::cvar::SetFlagByName(name, value))
      say("setting %s not set", name);
  }
  config.graphics = std::move(graphics);
  config.audio_factory = REX_AUDIO_BACKEND(ps5::AudioSystem);
  config.input_factory = [](bool) -> std::unique_ptr<rex::system::IInputSystem> {
    // The menus' input system: it knows which player each controller is and
    // hides buttons from the game while a menu is open.
    auto input = ps5::CreateMenuInput();
    auto pad = std::make_unique<ps5::PadDriver>();
    if (XSUCCEEDED(pad->Setup()))
      static_cast<rex::input::InputSystem*>(input.get())->AddDriver(ps5::WrapForMenus(std::move(pad)));
    return input;
  };

  say("runtime setup");
  auto status = runtime->Setup(PPCImageConfig, std::move(config));
  if (XFAILED(status)) {
    say("runtime setup failed: %08x", unsigned(status));
    return 1;
  }
  guest_base = runtime->virtual_membase();
  say("runtime ready, guest base %p", static_cast<void*>(guest_base));
  if (PPCImageConfig.register_modules)
    PPCImageConfig.register_modules(runtime->kernel_state());

  // The program's code is what the linker put around this function.
  const uint64_t here = reinterpret_cast<uint64_t>(&rex_boot);
  text_low = here > 0x8000000 ? here - 0x8000000 : 0x1000;
  text_high = here + 0x8000000;
  // From here a fault nothing handles is written to the log.
  rex::arch::ExceptionHandler::Install(report_fault, nullptr);
  check_physical(runtime->memory());
  say("clock: %llu ticks/s, guest uptime %u ms",
      static_cast<unsigned long long>(rex::chrono::Clock::QueryHostTickFrequency()),
      rex::chrono::Clock::QueryGuestUptimeMillis());
  say("loading default.xex");
  status = runtime->LoadXexImage("game:\\default.xex");
  if (XFAILED(status)) {
    say("loading failed: %08x", unsigned(status));
    return 1;
  }
  // The menus and the virtual portal, then a real Portal of Power in front of it.
  ps5::StartMenus(*runtime, presenter, game, settings);
  say("menus ready");
  if (!ps5::InstallPortal([](const char* line) { say("%s", line); }))
    say("portal: no real portal support");
  // Keeps the shaders the game has used, so they are built before the start
  // next time, without stopping the picture when they first appear.
  if (auto* gpu = runtime->graphics_system()) {
    if (const uint32_t title = runtime->kernel_state()->title_id()) {
      say("shader storage: %08X", unsigned(title));
      gpu->InitializeShaderStorage(runtime->cache_root(), title, true);
      say("shader storage ready");
    }
  }
  say("launching the game");
  auto thread = runtime->LaunchModule();
  if (!thread) {
    say("launch failed");
    return 1;
  }
  say("game thread started");
  // The achievements as RecompTrophy reads them (ps5_trophies.h).
  if (auto* kernel = runtime->kernel_state()) {
    auto module = kernel->GetExecutableModule();
    uint32_t data = 0, size = 0;
    char section[16];
    snprintf(section, sizeof(section), "%08X", module ? unsigned(module->title_id()) : 0);
    if (module && XSUCCEEDED(module->GetSection(section, &data, &size)) &&
        ps5::StartTrophies("/app0", module->title_id(),
                           runtime->memory()->TranslateVirtual(data), size))
      say("trophies: achievement list written");
    else
      say("trophies: achievement list not written");
    // The home screen's icon and music from the disc, where there are none yet.
    if (module && data) {
      const std::string problem =
          ps5::MakeHomeIcon(runtime->memory()->TranslateVirtual(data), size, "/app0");
      if (!problem.empty())
        say("%s", problem.c_str());
    }
    std::thread([game] {  // some seconds of work, beside the game
      try {
        const std::string problem = ps5::MakeHomeMusic(game, "/app0");
        if (!problem.empty())
          say("%s", problem.c_str());
      } catch (const std::exception& e) {
        say("musica: %s", e.what());
      }
    }).detach();
  }
  // What the game is told about player 1.
  if (auto* input = static_cast<rex::input::InputSystem*>(runtime->input_system())) {
    rex::input::X_INPUT_STATE state = {};
    say("pad: player 1 %s",
        input->GetState(0, &state) == 0 ? "connected" : "NOT connected");
  }
  static ps5::FrameRateNotice notice;
  for (int seconds = 5;; seconds += 5) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < until) {
      ps5::PumpMenus();
    ps5::UpdateTrophies();
      if (presenter) {
        auto* drawing = runtime->graphics_system();
        notice.Update(*presenter, drawing && drawing->guest_frame_count() > 0);
        presenter->PaintFromUIThread(true);
      }
      // The display's flips pace the painting; this only keeps a fault in it
      // from turning the loop into a spin.
      std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    // Every 5 s for two minutes, then once a minute.
    if (seconds > 120 && seconds % 60 != 0) {
      if (!thread->is_running())
        break;
      continue;
    }
    auto* gpu = runtime->graphics_system();
    say("still running after %d s (guest clock %u ms), game thread %s, frames %llu", seconds,
        rex::chrono::Clock::QueryGuestUptimeMillis(),
        thread->is_running() ? "running" : "ended",
        static_cast<unsigned long long>(gpu ? gpu->guest_frame_count() : 0));
#if defined(__PROSPERO__)
    size_t flexible = 0;
    if (sceKernelAvailableFlexibleMemorySize(&flexible) == 0)
      say("flexible memory free: %zu MiB", flexible >> 20);
#endif
    rex::FlushLogging();
    if (!thread->is_running())
      break;
  }
  say("done");
  _exit(0);
}
