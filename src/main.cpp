#include "image.hpp"
#include <algorithm>
#include <cstdio>
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#endif

#ifdef FF_HOST
#include "adapter.hpp"

extern "C" int ff_lichii_main(int, char**);
namespace ff {
struct Loaded {
    const Module* module;
    std::unique_ptr<Executable> code;
    uint64_t base{};
};
static std::vector<Loaded> modules;
void bindModule(const std::string& name, uint64_t base, uint64_t id) {
    if (id != 0x040041e0212ae000ULL) return;
    for (auto& m : modules) if (m.module->name == name) {
        m.base = base;
        std::cerr << "FZFr mapped " << name << " at 0x" << std::hex << base << std::dec << '\n';
    }
}
Match findBlock(uint64_t pc) {
    for (auto& m : modules) {
        if (!m.base || pc-m.base >= m.module->text.size()*4) continue;
        auto& table = m.module->blocks;
        auto off = pc-m.base;
        auto it = std::lower_bound(table.begin(),table.end(),off,
            [](const Block& b, uint64_t p){ return b.pc < p; });
        if (it == table.end() || it->pc != off) break;
        return {reinterpret_cast<const void*>(m.code->entry(it->offset)),m.base,
                m.module->text.data()+off/4,it->count};
    }
    return {};
}
void hit(uint64_t pc) {
    thread_local uint64_t count = 0;
    ++count;
    if (count == 1 || count == 1000 || count == 1000000)
        std::fprintf(stderr,"FZFr native blocks on this thread: %llu, last PC %#llx\n",
                     (unsigned long long)count, (unsigned long long)pc);
}
static int play(const fs::path& self, const Image& image) {
    for (auto& m : image.modules)
        modules.push_back({&m, std::make_unique<Executable>(m.code)});
    // Lichii uses a portable profile when a user directory is present.
    fs::current_path(self.parent_path());
    fs::create_directories("user");
    std::string exe = self.u8string(), game = image.source.u8string();
    char* argv[] = {exe.data(), game.data(), nullptr};
    return ff_lichii_main(2,argv);
}
}
#endif

namespace {
using namespace ff;
using namespace std;
fs::path pick() {
#ifdef _WIN32
    wchar_t file[32768]{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof dialog;
    dialog.lpstrTitle = L"Select Fast Fusion v0";
    dialog.lpstrFilter = L"Game package (*.nup)\0*.nup\0\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = 32768;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&dialog)) return fs::path(file);
#else
    if (getenv("DISPLAY") || getenv("WAYLAND_DISPLAY")) {
        auto pipe = popen("if command -v zenity >/dev/null; then zenity --file-selection "
                          "--title='Select Fast Fusion v0' --file-filter='*.nup'; "
                          "else kdialog --getopenfilename . '*.nup'; fi","r");
        if (pipe) {
            char file[4096]{};
            auto ok = fgets(file, sizeof file, pipe);
            if (!pclose(pipe) && ok) {
                string s(file);
                if (!s.empty() && s.back()=='\n') s.pop_back();
                return s;
            }
        }
    }
#endif
    return {};
}

int app(vector<fs::path> args, fs::path self) {
    Image image;
    bool built = readImage(self,image);
    if (args.size()==1 && args[0]=="--help") {
        cout << "FZFr 0.1.0  |  Fast Fusion v0 x86-64 recompiler\n"
             << "  fzfr [game.nup] [-o output]    Compile a local PC executable\n"
             << "  fzfr --check game.nup          Verify all package members\n"
             << "  fzfr --self-test               Test native translation\n"
             << "  FastFusion [--verify] [game.nup]   Use embedded code and linked assets\n";
        return 0;
    }
    if (args.size()==1 && args[0]=="--self-test") {
        selfTest();
        cout << "Native code tests passed\n";
        return 0;
    }
    if (built) {
        bool verify = !args.empty() && args.front()=="--verify";
        if (verify) args.erase(args.begin());
        if (args.size()>1) throw runtime_error("Expected at most one replacement NUP");
        if (!args.empty()) image.source = fs::absolute(args[0]);
        if (args.empty() && !fs::is_regular_file(image.source)) {
            auto adjacent = self.parent_path()/image.source.filename();
            image.source = fs::is_regular_file(adjacent) ? adjacent : pick();
            if (image.source.empty()) throw runtime_error("Original game not found. Pass a replacement NUP.");
            image.source = fs::absolute(image.source);
        }
        verifyImage(image);
        if (verify) return 0;
#ifdef FF_HOST
        return play(self,image);
#else
        cerr << "This build has no console runtime. Native verification completed. "
                "Use a host-enabled compiler for gameplay.\n";
        return 2;
#endif
    }
    if (args.size()==2 && args[0]=="--check") {
        Nup pkg(args[1]);
        size_t count=0;
        for (auto& entry : pkg.files()) {
            pkg.read(entry.path);
            if (++count%256 == 0) cout << count << "/" << pkg.files().size() << endl;
        }
        cout << "Verified " << count << " files\n";
        return 0;
    }
    const bool interactive = args.empty();
    if (interactive) {
        auto path = pick();
        if (path.empty()) { cerr << "Select a .nup or pass its path on the command line.\n"; return 1; }
        args.push_back(path);
    }
    if (args.size()!=1 && !(args.size()==3 && args[1]=="-o"))
        throw runtime_error("Expected game.nup [-o output], see --help");
#ifdef _WIN32
    fs::path dest = "FastFusion.exe";
#else
    fs::path dest = "FastFusion";
#endif
    if (interactive) {
        dest = self.parent_path()/dest;
#ifndef _WIN32
        if (const char* env = getenv("APPIMAGE")) dest = fs::path(env).parent_path()/dest.filename();
#endif
    }
    if (args.size()==3) dest=args[2];
    fs::path loader = self;
#ifndef FF_HOST
    auto host = self.parent_path()/"fzfr-host";
#ifdef _WIN32
    host += ".exe";
#endif
    if (fs::is_regular_file(host)) loader = host;
    else cout << "Compiler-only build. Output supports native verification, gameplay needs the runtime.\n";
#endif
    selfTest();
    generate(loader, args[0], dest);
    return 0;
}
}
int main(int argc, char** argv) try {
    vector<fs::path> args;
#ifdef _WIN32
    wchar_t file[32768];
    if (!GetModuleFileNameW(nullptr,file,32768)) throw runtime_error("Cannot locate compiler");
    auto wide = CommandLineToArgvW(GetCommandLineW(),&argc);
    if (!wide) throw runtime_error("Cannot parse command line");
    for (int i=1;i<argc;++i) args.emplace_back(wide[i]);
    LocalFree(wide);
    return app(args,file);
#else
    for (int i=1;i<argc;++i) args.emplace_back(argv[i]);
    return app(args,fs::canonical("/proc/self/exe"));
#endif
} catch (const std::exception& error) {
    std::cerr << "FZFr error: " << error.what() << '\n';
    return 1;
}
