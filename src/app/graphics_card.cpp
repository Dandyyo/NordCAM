#include "graphics_card.hpp"

#if defined(__linux__)
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <sys/wait.h>
#include <unistd.h>

namespace {
// The variables that libglvnd and the driver look at, by "PRIME render offload" in the readme of the driver.
constexpr const char *kOffload = "__NV_PRIME_RENDER_OFFLOAD", *kVendor = "__GLX_VENDOR_LIBRARY_NAME";
bool asked = false;

void askForIt() {
    setenv(kOffload, "1", 1);
    setenv(kVendor, "nvidia", 1);
}
// Makes a small window that is never seen, and looks at who draws in it.
bool draws() {
    using Choose = XVisualInfo* (*)(Display*, int, int*);
    using Create = void* (*)(Display*, XVisualInfo*, void*, Bool);
    using Use = Bool (*)(Display*, XID, void*);
    using Text = const unsigned char* (*)(unsigned);
    void* gl = dlopen("libGL.so.1", RTLD_NOW);
    if (!gl) return false;
    const auto choose = reinterpret_cast<Choose>(dlsym(gl, "glXChooseVisual"));
    const auto create = reinterpret_cast<Create>(dlsym(gl, "glXCreateContext"));
    const auto use = reinterpret_cast<Use>(dlsym(gl, "glXMakeCurrent"));
    const auto text = reinterpret_cast<Text>(dlsym(gl, "glGetString"));
    Display* display = XOpenDisplay(nullptr);
    if (!choose || !create || !use || !text || !display) return false;
    int wanted[] = {4 /* GLX_RGBA */, 5 /* GLX_DOUBLEBUFFER */, 12 /* GLX_DEPTH_SIZE */, 16, 0};
    XVisualInfo* visual = choose(display, DefaultScreen(display), wanted);
    if (!visual) return false;
    XSetWindowAttributes look{};
    look.colormap = XCreateColormap(display, RootWindow(display, visual->screen), visual->visual, AllocNone);
    const Window window = XCreateWindow(display, RootWindow(display, visual->screen), 0, 0, 16, 16, 0, visual->depth, InputOutput, visual->visual, CWColormap | CWBorderPixel, &look);
    void* context = create(display, visual, nullptr, True);
    if (!context || !use(display, window, context)) return false;
    const auto* vendor = reinterpret_cast<const char*>(text(0x1F00 /* GL_VENDOR */));
    return vendor && std::strstr(vendor, "NVIDIA");
}
// In a process of its own, so that whatever goes wrong there does not reach this one.
bool tried() {
    const pid_t child = fork();
    if (child < 0) return false;
    if (child == 0) {
        if (!freopen("/dev/null", "w", stderr)) _exit(1); // the X library tells about errors there
        askForIt();
        _exit(draws() ? 0 : 1);
    }
    const timespec wait{0, 5'000'000};
    for (int i = 0; i < 600; ++i) { // three seconds
        int status = 0;
        const pid_t done = waitpid(child, &status, WNOHANG);
        if (done == child) return WIFEXITED(status) && WEXITSTATUS(status) == 0;
        if (done < 0) return false;
        nanosleep(&wait, nullptr);
    }
    kill(child, SIGKILL);
    waitpid(child, nullptr, 0);
    return false;
}
} // namespace

bool hasFastGraphicsCard(const std::string& driver, const std::string& devices) {
    if (access(driver.c_str(), R_OK) != 0) return false;
    const auto line = [](const std::filesystem::path& file) { std::string text; std::ifstream(file) >> text; return text; };
    std::error_code gone;
    for (std::filesystem::directory_iterator at(devices, gone), end; !gone && at != end; at.increment(gone))
        if (line(at->path() / "class").starts_with("0x03") && line(at->path() / "vendor") != "0x10de") return true; // draws, and is from somebody else
    return false;
}
std::vector<const char*> fastCardVariables() { return asked ? std::vector<const char*>{kOffload, kVendor} : std::vector<const char*>{}; }
bool useFastGraphicsCard() {
    // Somebody has chosen already, such as with prime-run.
    for (const char* name : {kOffload, kVendor, "DRI_PRIME"}) if (std::getenv(name)) return false;
    if (!hasFastGraphicsCard() || !tried()) return false;
    askForIt();
    return asked = true;
}
#else
bool hasFastGraphicsCard(const std::string&, const std::string&) { return false; }
std::vector<const char*> fastCardVariables() { return {}; }
bool useFastGraphicsCard() { return false; }
#endif
