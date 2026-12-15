// Test dell'aggiornamento automatico: ricompilazione con CMake di un piccolo
// progetto di prova (stesso generatore della build), errore di compilazione
// con ripristino, reinstallazione di un programma installato.
#include "AudioApp.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

extern int g_failures;
extern int g_checks;

#define CHECK(cond)                                                                 \
    do {                                                                            \
        ++g_checks;                                                                 \
        if (!(cond)) {                                                              \
            ++g_failures;                                                           \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << "  " #cond "\n"; \
        }                                                                           \
    } while (0)

namespace fs = std::filesystem;

namespace {
void writeFile(const fs::path& p, const std::string& text) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << text;
}

#ifdef _WIN32
const char* kExeSuffix = ".exe";
#else
const char* kExeSuffix = "";
#endif
} // namespace

void testRebuildProgram() {
    zl8::AppConfig cfg;
    CHECK(cfg.updates.autoInstall);
    CHECK(zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config","version":1,"updates":{"autoInstall":false}})", cfg).ok);
    CHECK(!cfg.updates.autoInstall);
    zl8::AppConfig back;
    CHECK(zl8::parseConfig(zl8::configToJson(cfg), back).ok && !back.updates.autoInstall);

    zl8::BuildInfo b;
    b.binaryDir = "/percorso/inesistente";
    b.cmakeCommand = ZL8_TEST_CMAKE;
    b.buildConfig = "Release";
    const auto cmd = zl8::rebuildCommand(b);
    CHECK(cmd.size() == 8 && cmd[0] == ZL8_TEST_CMAKE && cmd[1] == "--build" && cmd[2] == b.binaryDir &&
          cmd[4] == "ZoomL8Advanced" && cmd[7] == "Release");
    std::string out, err;
    CHECK(!zl8::rebuildProgram(b, {}, out, err) && err.find("non trovata") != std::string::npos);
    CHECK(zl8::oldExecutablePath("/x/prog").filename() == "prog.old");
    CHECK(!zl8::currentExecutable().empty());

    // Progetto di prova: un eseguibile ZoomL8Advanced con componente di installazione.
    const fs::path root = fs::temp_directory_path() /
                          ("zl8_rebuild_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const fs::path src = root / "src", bin = root / "build", prefix = root / "installato";
    fs::create_directories(src);
    writeFile(src / "CMakeLists.txt",
              "cmake_minimum_required(VERSION 3.16)\nproject(prova C)\n"
              "add_executable(ZoomL8Advanced main.c)\n"
              "install(TARGETS ZoomL8Advanced RUNTIME DESTINATION bin COMPONENT ZoomL8Advanced)\n");
    writeFile(src / "main.c", "int main(void) { return 1; }\n");
    int code = -1;
    std::vector<std::string> conf = {ZL8_TEST_CMAKE, "-S", src.string(), "-B", bin.string(), "-G", ZL8_TEST_GENERATOR};
    if (std::string(ZL8_TEST_GENERATOR_PLATFORM).size()) {
        conf.push_back("-A");
        conf.push_back(ZL8_TEST_GENERATOR_PLATFORM);
    }
    const bool configured = zl8::runProgram(conf, out, code, err) && code == 0;
    CHECK(configured);
    if (!configured) {
        std::cerr << "configurazione del progetto di prova non riuscita:\n" << out << err << "\n";
        return;
    }
    b.binaryDir = bin.string();
    b.buildConfig = "Debug";
    const bool multiConfig = fs::exists(bin / "prova.sln");
    if (!multiConfig) b.buildConfig.clear();  // Ninja / Makefile: configurazione singola
    const fs::path exe = (multiConfig ? bin / "Debug" : bin) / (std::string("ZoomL8Advanced") + kExeSuffix);

    // 1. Prima compilazione (eseguibile non ancora presente).
    CHECK(zl8::rebuildProgram(b, exe, out, err));
    CHECK(fs::exists(exe));
    // 2. Sorgente cambiato: ricompilato; su Windows il vecchio resta come .old.
    writeFile(src / "main.c", "int main(void) { return 7; }\n");
    CHECK(zl8::rebuildProgram(b, exe, out, err));
    CHECK(fs::exists(exe));
    out.clear();
    CHECK(zl8::runProgram({exe.string()}, out, code, err) && code == 7);
#ifdef _WIN32
    CHECK(fs::exists(zl8::oldExecutablePath(exe)));
#endif
    zl8::removeOldExecutable(exe);
    CHECK(!fs::exists(zl8::oldExecutablePath(exe)));
    // 3. Errore di compilazione: false, messaggio, il programma di prima resta.
    writeFile(src / "main.c", "int main(void) { return 7 }\n");
    err.clear();
    CHECK(!zl8::rebuildProgram(b, exe, out, err));
    CHECK(err.find("compilazione non riuscita") != std::string::npos);
    CHECK(fs::exists(exe));
    // 4. Programma installato fuori dalla build: ricompilato e reinstallato nel suo prefisso.
    writeFile(src / "main.c", "int main(void) { return 9; }\n");
    const fs::path installed = prefix / "bin" / (std::string("ZoomL8Advanced") + kExeSuffix);
    CHECK(zl8::rebuildProgram(b, installed, out, err));
    CHECK(fs::exists(installed));
    if (fs::exists(installed)) CHECK(zl8::runProgram({installed.string()}, out, code, err) && code == 9);

    std::error_code ec;
    fs::remove_all(root, ec);
}
