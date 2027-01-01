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
    do{                                                                            \
        ++g_checks;                                                                 \
        if(!(cond)){                                                               \
            ++g_failures;                                                           \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << "  " #cond "\n"; \
        }                                                                           \
    } while(0)

namespace fs = std::filesystem;

namespace {
/**
 * @brief Scrive un file di testo.
 * @param p Percorso del file.
 * @param text Contenuto da scrivere.
 */
void writeFile(const fs::path& p, const std::string& text)
{
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << text;
}

#ifdef _WIN32
const char* kExeSuffix = ".exe";
#else
const char* kExeSuffix = "";
#endif
}  // namespace

/**
 * @brief Verifica che file e risposte costruiti male siano rifiutati.
 *
 * File e risposte costruiti male o apposta: rifiutati senza eccezioni.
 */
static void testHostileInput()
{
    std::string err;
    zl8::SongProfile p;
    zl8::Setlist sl;
    zl8::FxSettings fx;
    zl8::TunerSettings ts;
    zl8::UpdateInfo info;
    CHECK(!zl8::profileFromJson(R"({"format":1})", {}, p, err));
    CHECK(!zl8::profileFromJson(R"({"format":"ZoomL8Advanced.SongProfile","version":"x"})", {}, p, err));
    CHECK(!zl8::setlistFromJson(R"({"format":1})", sl, err));
    CHECK(!zl8::fxPresetFromJson(R"({"format":1})", fx, err));
    CHECK(!zl8::tunerSettingsFromJson(R"({"format":1})", ts));
    CHECK(zl8::parseCompareResponse(R"({"status":1,"ahead_by":"x"})", info, err) && !info.available);
    CHECK(zl8::parseCompareResponse(R"({"status":"ahead","ahead_by":2,"commits":[{"commit":3}],"html_url":5})", info, err) &&
          info.aheadBy == 2 && info.commits.empty());
    CHECK(zl8::compareVersions("v99999999999999999999.0", "1.0") > 0);

    const fs::path root = fs::temp_directory_path() /
                          ("zl8_ostili_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root / "s");
    writeFile(root / "s" / "InfoSessione.json", R"({"format":1,"recovered":"x"})");
    CHECK(zl8::findInterruptedSessions(root).empty());

    // Spartiti: testo non UTF-8, durate infinite, numeri enormi, ripetizioni senza fine.
    auto score = [&](const std::string& measures, zl8::Score& s) {
        return zl8::parseMusicXml("<score-partwise><part-list><score-part id=\"P\"/></part-list><part id=\"P\">" + measures +
                                      "</part></score-partwise>",
                                  s, err);
    };
    const std::string pitch = "<note><pitch><step>C</step><octave>4</octave></pitch><duration>";
    zl8::Score s;
    CHECK(score("<measure number=\"1\"><direction><direction-type><rehearsal>A\xFF\xC3\xA8</rehearsal></direction-type></direction>" +
                    pitch + "1</duration></note></measure>",
                s));
    CHECK(s.marks.size() == 1 && s.marks[0].text == "A?\xC3\xA8");
    for(const char* d : {"1e300", "inf", "nan", "-5", "100000000"}){
        CHECK(score("<measure number=\"1\">" + pitch + d + "</duration></note></measure>", s));
        CHECK(s.length() > 0 && s.length() <= 1024);
    }
    CHECK(score("<measure number=\"1\"><attributes><time><beats>99999999999</beats><beat-type>4</beat-type></time></attributes>"
                "<note><pitch><step>C</step><octave>2000000000</octave></pitch><duration>1</duration></note></measure>",
                s));
    CHECK(s.notes.size() == 1 && s.notes[0].midi < 200);
    std::string many;
    for(int i = 0; i < 400; ++i){
        many += pitch + "900</duration></note>";
    }
    std::string rep;
    for(int i = 0; i < 40; ++i){
        rep += "<measure>" + many + "<barline><repeat direction=\"backward\" times=\"16\"/></barline></measure>";
    }
    CHECK(score(rep, s) && s.length() <= 200000 && s.notes.size() <= 2000000);

    // Nomi fuori dalla codifica di Windows (path::string() lancerebbe un'eccezione).
    const fs::path odd = root / fs::path(u8"\U0001F3BB \u30D0\u30A4\u30AA\u30EA\u30F3");
    fs::create_directories(odd / "PROJECT" / fs::path(u8"\u97F3\u697D \U0001F3BB"));
    writeFile(odd / "PROJECT" / fs::path(u8"\u97F3\u697D \U0001F3BB") / "TRACK01.WAV", "x");
    zl8::scanSdCard(root);
    const auto card = zl8::scanSdCard(odd);
    CHECK(card.l8 && card.projects.size() == 1 && card.projects[0].name == "\xE9\x9F\xB3\xE6\xA5\xBD \xF0\x9F\x8E\xBB");
    if(!card.projects.empty()){
        CHECK(zl8::sdCopyPlan(card.projects[0], root / "copie").size() == 1);
    }
#ifndef _WIN32
    zl8::AppConfig cfg;
    CHECK(zl8::saveConfig(root / "user.json", cfg, err));
    CHECK((fs::status(root / "user.json").permissions() & (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none);
#endif
    std::error_code ec;
    fs::remove_all(root, ec);
}

/**
 * @brief Verifica la ricompilazione e la reinstallazione del programma.
 */
void testRebuildProgram()
{
    testHostileInput();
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
    if(std::string(ZL8_TEST_GENERATOR_PLATFORM).size()){
        conf.push_back("-A");
        conf.push_back(ZL8_TEST_GENERATOR_PLATFORM);
    }
    const bool configured = zl8::runProgram(conf, out, code, err) && code == 0;
    CHECK(configured);
    if(!configured){
        std::cerr << "configurazione del progetto di prova non riuscita:\n"
                  << out << err << "\n";
        return;
    }
    b.binaryDir = bin.string();
    b.buildConfig = "Debug";
    const bool multiConfig = fs::exists(bin / "prova.sln");
    if(!multiConfig){
        b.buildConfig.clear();  // Ninja / Makefile: configurazione singola
    }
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
    if(fs::exists(installed)){
        CHECK(zl8::runProgram({installed.string()}, out, code, err) && code == 9);
    }

    std::error_code ec;
    fs::remove_all(root, ec);
}
