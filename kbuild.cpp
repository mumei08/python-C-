#include <algorithm>
#include <filesystem>
#include <iostream>
#include <span>
#include <cstdlib>
#include <string>
#include <string_view>

namespace fs = std::filesystem;
using Args = std::span<char*>;

static int run(std::string_view cmd, const fs::path& cwd = fs::current_path()) {
#ifdef _WIN32
    return std::system(("cd /d \"" + cwd.string() + "\" && " + std::string(cmd)).c_str());
#else
    return std::system(("cd '" + cwd.string() + "' && " + std::string(cmd)).c_str());
#endif
}

static std::string arg_after(Args args, std::string_view flag) {
    for (auto it = args.begin(); it != args.end() - 1; ++it)
        if (*it == flag) return *std::next(it);
    return {};
}

static bool has_flag(Args args, std::string_view flag) {
    return std::any_of(args.begin(), args.end(),
               [&](std::string_view a){ return a == flag; });
}

// ---------------- Python ----------------

int build_python(Args args) {
    if (args.size() < 3) {
        std::cerr << "usage: kbuild python <file> [-icon icon.ico] [-v version.txt]\n";
        return 1;
    }

    auto it = std::find_if(args.begin() + 2, args.end(),
                  [](std::string_view a){ return !a.starts_with('-'); });
    if (it == args.end() || !fs::exists(*it)) {
        std::cerr << "Error: Python script not specified or does not exist\n";
        return 1;
    }

    fs::path main = fs::absolute(*it);
    std::string name    = main.stem().string();
    std::string icon    = arg_after(args, "-icon");
    std::string version = arg_after(args, "-v");
    if (version.empty()) version = arg_after(args, "--version");

    std::string cmd = "pyinstaller --onefile --noconsole ";
    if (!icon.empty())    cmd += "--icon=" + icon + " ";
    if (!version.empty()) cmd += "--version-file=" + version + " ";
    cmd += "\"" + main.string() + "\"";

    if (run(cmd) != 0) return 1;

    fs::remove(name + ".spec");
    fs::remove_all("build");

    fs::path distExe = fs::path("dist") / (name + ".exe");
    if (!fs::exists(distExe)) {
        std::cerr << "Error: " << distExe << " does not exist\n";
        return 1;
    }

    fs::rename(distExe, name + ".exe");
    fs::remove_all("dist");
    return 0;
}

// ---------------- C++ ----------------

int build_cpp(Args args) {
    if (args.size() < 4) {
        std::cerr << "usage: kbuild cpp (-mingw|-msvc) -exe app CMakeLists.txt [-qt path]\n";
        return 1;
    }

    auto cmakeIt = std::find_if(args.begin() + 2, args.end(), [](std::string_view a){
        return fs::path(a).filename() == "CMakeLists.txt" && fs::exists(a);
    });
    if (cmakeIt == args.end()) {
        std::cerr << "CMakeLists.txt not found\n";
        return 1;
    }

    bool        mingw    = has_flag(args, "-mingw");
    std::string qt       = arg_after(args, "-qt");
    std::string exe      = arg_after(args, "-exe");
    fs::path    buildDir = fs::absolute(*cmakeIt).parent_path() / "build";

    fs::remove_all(buildDir);
    fs::create_directory(buildDir);

    std::string cmakeCmd = "cmake ..";
    if (mingw)       cmakeCmd += " -G \"MinGW Makefiles\"";
    if (!qt.empty()) cmakeCmd += " -DCMAKE_PREFIX_PATH=\"" + qt + "\"";

    if (run(cmakeCmd, buildDir) != 0) return 1;
    if (run(mingw ? "mingw32-make" : "cmake --build .", buildDir) != 0) return 1;

    if (!qt.empty() && !exe.empty())
        run("\"" + (fs::path(qt) / "bin" / "windeployqt.exe").string() + "\" \""
            + (buildDir / (exe + ".exe")).string() + "\"");

    return 0;
}

// ---------------- main ----------------

int main(int argc, char** argv) {
    Args args(argv, argc);
    if (argc < 2) { std::cerr << "usage: kbuild <python|cpp> ...\n"; return 1; }

    std::string_view lang = argv[1];
    if (lang == "python") return build_python(args);
    if (lang == "cpp")    return build_cpp(args);

    std::cerr << "unknown command\n";
    return 1;
}
