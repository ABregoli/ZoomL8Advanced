// Test del controllo remoto: comandi, configurazione e server HTTP reale
// (client cpp-httplib su 127.0.0.1, porta scelta dal sistema).
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <httplib.h>

#include "AudioApp.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <iostream>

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

using nlohmann::json;
using zl8::RemoteCommand;
using T = zl8::RemoteCommand::Type;

/**
 * @brief Verifica l'interpretazione dei comandi remoti.
 */
void testRemoteCommands()
{
    RemoteCommand c;
    std::string err;
    CHECK(zl8::parseRemoteCommand(json::parse(R"({"t":"fader","s":3,"pos":0.76})"), c, err));
    CHECK(c.type == T::Fader && c.strip == 3 && std::fabs(c.value) < 0.01f);  // 0.76 = 0 dB
    CHECK(zl8::parseRemoteCommand(json::parse(R"({"t":"fader","s":0,"pos":0})"), c, err));
    CHECK(c.value == zl8::kFaderMinDb);
    CHECK(zl8::parseRemoteCommand(json::parse(R"({"t":"fader","s":0,"v":50})"), c, err));
    CHECK(c.value == zl8::kFaderMaxDb);  // limitato
    CHECK(zl8::parseRemoteCommand(json::parse(R"({"t":"pan","s":1,"v":-3})"), c, err));
    CHECK(c.type == T::Pan && c.value == -1.0f);
    CHECK(zl8::parseRemoteCommand(json::parse(R"({"t":"mute","s":2,"on":true})"), c, err));
    CHECK(c.type == T::Mute && c.on);
    CHECK(zl8::parseRemoteCommand(json::parse(R"({"t":"solo","s":2,"on":false})"), c, err));
    CHECK(c.type == T::Solo && !c.on);
    CHECK(zl8::parseRemoteCommand(json::parse(R"({"t":"send","m":3,"s":5,"v":-6})"), c, err));
    CHECK(c.type == T::SendLevel && c.bus == 3 && c.strip == 5 && c.value == -6.0f);
    CHECK(zl8::parseRemoteCommand(json::parse(R"({"t":"monitorMute","m":0,"on":true})"), c, err));
    CHECK(c.type == T::MonitorMute && c.bus == 0 && c.on);
    CHECK(zl8::parseRemoteCommand(json::parse(R"({"t":"master","pos":1})"), c, err));
    CHECK(c.type == T::MasterFader && c.value == zl8::kFaderMaxDb);
    CHECK(zl8::parseRemoteCommand(json::parse(R"({"t":"live","a":"nextScene"})"), c, err));
    CHECK(c.type == T::Live && c.action == 7);
    CHECK(zl8::parseRemoteCommand(json::parse(R"({"t":"rec","a":"start"})"), c, err));
    CHECK(c.type == T::Record && c.on);
    CHECK(zl8::parseRemoteCommand(json::parse(R"({"t":"rec","a":"stop"})"), c, err));
    CHECK(c.type == T::Record && !c.on);
    CHECK(zl8::parseRemoteCommand(json::parse(R"({"t":"metro","on":true})"), c, err));
    CHECK(c.type == T::Metronome && c.on);
    CHECK(!zl8::parseRemoteCommand(json::parse(R"({"t":"rec"})"), c, err));
    CHECK(!zl8::parseRemoteCommand(json::parse(R"({"t":"rec","a":"toggle"})"), c, err));
    CHECK(!zl8::parseRemoteCommand(json::parse(R"({"t":"metro","on":1})"), c, err));

    // Rifiutati: tipo sconosciuto, indici fuori range o del tipo sbagliato, campi mancanti.
    CHECK(!zl8::parseRemoteCommand(json::parse(R"({"t":"boom"})"), c, err));
    CHECK(!zl8::parseRemoteCommand(json::parse(R"({"t":"fader","s":-1,"v":0})"), c, err));
    CHECK(!zl8::parseRemoteCommand(json::parse(R"({"t":"fader","s":"3","v":0})"), c, err));
    CHECK(!zl8::parseRemoteCommand(json::parse(R"({"t":"fader","s":3})"), c, err));
    CHECK(!zl8::parseRemoteCommand(json::parse(R"({"t":"send","m":4,"s":1,"v":0})"), c, err));
    CHECK(!zl8::parseRemoteCommand(json::parse(R"({"t":"mute","s":1,"on":1})"), c, err));
    CHECK(!zl8::parseRemoteCommand(json::parse(R"({"t":"live","a":"esplodi"})"), c, err));
    CHECK(!zl8::parseRemoteCommand(json::parse(R"([1,2])"), c, err));

    // Configurazione: valori validi letti, PIN non valido tolto e server spento.
    zl8::AppConfig cfg;
    CHECK(!cfg.remote.enabled && cfg.remote.port == 8080 && cfg.remote.pin.empty());
    auto r = zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config","version":1,"remote":{"enabled":true,"port":9000,"pin":"4321"}})", cfg);
    CHECK(r.ok && r.warnings.empty());
    CHECK(cfg.remote.enabled && cfg.remote.port == 9000 && cfg.remote.pin == "4321");
    zl8::AppConfig back;
    CHECK(zl8::parseConfig(zl8::configToJson(cfg), back).ok && back.remote.pin == "4321" && back.remote.port == 9000);
    r = zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config","version":1,"remote":{"enabled":true,"port":80,"pin":"12a"}})", cfg);
    CHECK(r.ok && r.warnings.size() == 2);
    CHECK(cfg.remote.port == 8080 && cfg.remote.pin.empty() && !cfg.remote.enabled);

    // La pagina è incorporata nell'eseguibile.
    CHECK(zl8::remotePageHtml().find("ZOOM L-8 ADVANCED") != std::string_view::npos);
    CHECK(zl8::remotePageHtml().rfind("</html>") != std::string_view::npos);
}

/**
 * @brief Verifica pagine, PIN e comandi del server HTTP.
 */
void testRemoteServerHttp()
{
    zl8::RemoteServer srv;
    std::string err;
    CHECK(srv.start("127.0.0.1", 0, "2468", err));
    CHECK(srv.running() && srv.port() > 0);
    if(!srv.running()){
        return;
    }
    srv.publishState(R"({"hello":1})");

    httplib::Client cli("127.0.0.1", static_cast<int>(srv.port()));
    cli.set_connection_timeout(2, 0);
    cli.set_read_timeout(2, 0);

    auto page = cli.Get("/");
    CHECK(page && page->status == 200 && page->body.find("ZOOM L-8 ADVANCED") != std::string::npos);
    auto info = cli.Get("/api/info");
    CHECK(info && info->status == 200 && json::parse(info->body).value("pin", false));

    // Senza PIN o con PIN errato: 401, e lo stato non esce.
    auto st = cli.Get("/api/state");
    CHECK(st && st->status == 401);
    st = cli.Get("/api/state", httplib::Headers{{"X-ZL8-PIN", "0000"}});
    CHECK(st && st->status == 401);
    const httplib::Headers ok = {{"X-ZL8-PIN", "2468"}};
    st = cli.Get("/api/state", ok);
    CHECK(st && st->status == 200 && st->body == R"({"hello":1})");
    // Ora del PC per i battiti: cresce fra una risposta e l'altra.
    const std::string t1 = st ? st->get_header_value("X-ZL8-Time") : "";
    st = cli.Get("/api/state", ok);
    const std::string t2 = st ? st->get_header_value("X-ZL8-Time") : "";
    CHECK(!t1.empty() && !t2.empty() && t1.find_first_not_of("0123456789") == std::string::npos);
    CHECK(!t1.empty() && !t2.empty() && std::stoll(t2) > std::stoll(t1));

    // Comandi: uno singolo e un elenco arrivano nella coda, in ordine.
    auto res = cli.Post("/api/cmd", ok, R"({"t":"mute","s":2,"on":true})", "application/json");
    CHECK(res && res->status == 200);
    res = cli.Post("/api/cmd", ok, R"([{"t":"fader","s":1,"v":-6},{"t":"live","a":"play"}])", "application/json");
    CHECK(res && res->status == 200);
    auto cmds = srv.takeCommands();
    CHECK(cmds.size() == 3);
    if(cmds.size() == 3){
        CHECK(cmds[0].type == T::Mute && cmds[0].strip == 2 && cmds[0].on);
        CHECK(cmds[1].type == T::Fader && cmds[1].value == -6.0f);
        CHECK(cmds[2].type == T::Live && cmds[2].action == 3);
    }
    CHECK(srv.takeCommands().empty());
    // Il dispositivo autorizzato compare tra i client recenti.
    const auto clients = srv.recentClients(10.0);
    CHECK(clients.size() == 1 && clients[0].address == "127.0.0.1");

    // Un comando non valido scarta tutta la richiesta.
    res = cli.Post("/api/cmd", ok, R"([{"t":"mute","s":2,"on":true},{"t":"boh"}])", "application/json");
    CHECK(res && res->status == 400);
    res = cli.Post("/api/cmd", ok, "{rotto", "application/json");
    CHECK(res && res->status == 400);
    CHECK(srv.takeCommands().empty());
    // Comando senza PIN: rifiutato, niente in coda.
    res = cli.Post("/api/cmd", R"({"t":"mute","s":2,"on":true})", "application/json");
    CHECK(res && res->status == 401);
    CHECK(srv.takeCommands().empty());

    // Dopo una richiesta rifiutata il dispositivo non risulta più autorizzato.
    CHECK(srv.recentClients(10.0).empty());

    // Troppi PIN errati: l'indirizzo resta bloccato anche con il PIN giusto.
    for(int i = 0; i < zl8::RemoteServer::kMaxPinFailures; ++i){
        cli.Get("/api/state", httplib::Headers{{"X-ZL8-PIN", "1111"}});
    }
    st = cli.Get("/api/state", ok);
    CHECK(st && st->status == 429);

    srv.stop();
    CHECK(!srv.running());
    CHECK(!cli.Get("/api/info"));

    // Senza PIN il server risponde a tutti; si può riavviare.
    CHECK(srv.start("127.0.0.1", 0, "", err));
    httplib::Client cli2("127.0.0.1", static_cast<int>(srv.port()));
    st = cli2.Get("/api/state");
    CHECK(st && st->status == 200);
    srv.stop();

    // Un altro sito aperto nel browser non può comandare il mixer né leggere lo stato.
    CHECK(srv.start("127.0.0.1", 0, "", err));
    httplib::Client web("127.0.0.1", static_cast<int>(srv.port()));
    const std::string self = "127.0.0.1:" + std::to_string(srv.port());
    const char* cmd = R"({"t":"master","pos":1})";
    auto r = web.Post("/api/cmd", httplib::Headers{{"Origin", "http://altro-sito.example"}}, cmd, "text/plain");
    CHECK(r && r->status == 403 && srv.takeCommands().empty());
    r = web.Post("/api/cmd", httplib::Headers{{"Origin", "null"}}, cmd, "text/plain");
    CHECK(r && r->status == 403 && srv.takeCommands().empty());
    r = web.Get("/api/state", httplib::Headers{{"Host", "altro-sito.example"}});
    CHECK(r && r->status == 403);
    r = web.Post("/api/cmd", httplib::Headers{{"Origin", "http://" + self}}, cmd, "application/json");
    CHECK(r && r->status == 200 && srv.takeCommands().size() == 1);
    r = web.Get("/");
    CHECK(r && r->get_header_value("X-Frame-Options") == "DENY" && r->has_header("Content-Security-Policy"));
    srv.stop();

    CHECK(zl8::isLocalHostName("192.168.137.1:8080") && zl8::isLocalHostName("localhost:8080"));
    CHECK(zl8::isLocalHostName("pc-palco:8080") && zl8::isLocalHostName("pc.local") && zl8::isLocalHostName("[::1]:8080"));
    CHECK(!zl8::isLocalHostName("sito.example:8080") && !zl8::isLocalHostName("192.168.1.1.sito.example") && !zl8::isLocalHostName(""));

    // Troppi codici errati in tutto: fermati i nuovi, non chi è già entrato.
    // (Linux risponde su tutta la rete 127.0.0.0/8: ogni indirizzo è un apparecchio diverso.)
#ifdef __linux__
    CHECK(srv.start("0.0.0.0", 0, "13579", err));
    auto ask = [&](const std::string& from, const std::string& pin) {
        httplib::Client c("127.0.0.1", static_cast<int>(srv.port()));
        c.set_interface(from);
        const auto x = c.Get("/api/state", httplib::Headers{{"X-ZL8-PIN", pin}});
        return x ? x->status : -1;
    };
    CHECK(ask("127.0.0.2", "13579") == 200);
    for(int i = 0; i < zl8::RemoteServer::kMaxTotalPinFailures; ++i){
        CHECK(ask("127.0.1." + std::to_string(i + 1), "00000") == 401);
    }
    CHECK(ask("127.0.2.1", "13579") == 429);
    CHECK(ask("127.0.0.2", "13579") == 200);
    srv.stop();
#endif

    const auto a = zl8::randomRemotePin(), b = zl8::randomRemotePin(), c3 = zl8::randomRemotePin();
    CHECK(a.size() == 6 && a.find_first_not_of("0123456789") == std::string::npos && !(a == b && b == c3));
}
