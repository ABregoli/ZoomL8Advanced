// Controllo remoto via web: server HTTP (cpp-httplib) in thread propri.
// Il server non tocca mai il mixer né la GUI: legge l'ultimo stato pubblicato
// dalla GUI e mette i comandi in una coda che la GUI svuota nel suo timer.
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00  // cpp-httplib richiede Windows 10 o successivo
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <httplib.h>

#ifdef _WIN32
#include <iphlpapi.h>
#pragma comment(lib, "iphlpapi.lib")
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#endif

#include "AudioApp.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <map>
#include <random>

namespace zl8 {

using json = nlohmann::json;
using Clock = std::chrono::steady_clock;

// ---------------------------------------------------------------------------
// Comandi
// ---------------------------------------------------------------------------
namespace {
/**
 * @brief Legge un indice intero e ne controlla i limiti.
 * @param j Oggetto JSON.
 * @param key Nome del campo.
 * @param maxExclusive Limite superiore escluso.
 * @param out Valore letto.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool readIndex(const json& j, const char* key, int maxExclusive, int& out, std::string& error)
{
    const auto it = j.find(key);
    if(it == j.end() || !it->is_number_integer()){
        error = std::string("campo \"") + key + "\" mancante o non intero";
        return false;
    }
    const auto v = it->get<long long>();
    if(v < 0 || v >= maxExclusive){
        error = std::string("campo \"") + key + "\" fuori range";
        return false;
    }
    out = static_cast<int>(v);
    return true;
}

/**
 * @brief Legge il valore di accensione di un comando.
 * @param j Oggetto JSON.
 * @param out Valore letto.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool readBool(const json& j, bool& out, std::string& error)
{
    const auto it = j.find("on");
    if(it == j.end() || !it->is_boolean()){
        error = "campo \"on\" mancante o non booleano";
        return false;
    }
    out = it->get<bool>();
    return true;
}

/**
 * @brief Livello: "pos" (corsa 0..1 del fader, stessa scala della GUI) oppure "v" (dB).
 * @param j Oggetto JSON.
 * @param out Valore letto.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool readLevel(const json& j, float& out, std::string& error)
{
    if(const auto it = j.find("pos"); it != j.end() && it->is_number()){
        const double p = it->get<double>();
        if(!std::isfinite(p)){
            error = "\"pos\" non valido";
            return false;
        }
        out = faderPosToDb(static_cast<float>(std::clamp(p, 0.0, 1.0)));
        return true;
    }
    if(const auto it = j.find("v"); it != j.end() && it->is_number()){
        const double v = it->get<double>();
        if(!std::isfinite(v)){
            error = "\"v\" non valido";
            return false;
        }
        out = static_cast<float>(std::clamp(v, static_cast<double>(kFaderMinDb), static_cast<double>(kFaderMaxDb)));
        return true;
    }
    error = "manca \"pos\" o \"v\"";
    return false;
}
}  // namespace

bool parseRemoteCommand(const json& j, RemoteCommand& out, std::string& error)
{
    if(!j.is_object()){
        error = "il comando deve essere un oggetto JSON";
        return false;
    }
    const auto t = j.find("t");
    if(t == j.end() || !t->is_string()){
        error = "campo \"t\" mancante";
        return false;
    }
    const std::string type = t->get<std::string>();
    constexpr int kMaxStrip = 256;
    const int kBuses = static_cast<int>(kMonitorBuses);
    RemoteCommand c;
    using T = RemoteCommand::Type;
    bool ok = false;
    if(type == "fader"){
        c.type = T::Fader;
        ok = readIndex(j, "s", kMaxStrip, c.strip, error) && readLevel(j, c.value, error);
    }
    else if(type == "pan"){
        c.type = T::Pan;
        ok = readIndex(j, "s", kMaxStrip, c.strip, error);
        if(ok){
            const auto v = j.find("v");
            ok = v != j.end() && v->is_number() && std::isfinite(v->get<double>());
            if(ok){
                c.value = static_cast<float>(std::clamp(v->get<double>(), -1.0, 1.0));
            }
            else{
                error = "\"v\" del pan mancante";
            }
        }
    }
    else if(type == "mute" || type == "solo"){
        c.type = type == "mute" ? T::Mute : T::Solo;
        ok = readIndex(j, "s", kMaxStrip, c.strip, error) && readBool(j, c.on, error);
    }
    else if(type == "master"){
        c.type = T::MasterFader;
        ok = readLevel(j, c.value, error);
    }
    else if(type == "masterMute"){
        c.type = T::MasterMute;
        ok = readBool(j, c.on, error);
    }
    else if(type == "send"){
        c.type = T::SendLevel;
        ok = readIndex(j, "m", kBuses, c.bus, error) && readIndex(j, "s", kMaxStrip, c.strip, error) &&
             readLevel(j, c.value, error);
    }
    else if(type == "sendMute"){
        c.type = T::SendMute;
        ok = readIndex(j, "m", kBuses, c.bus, error) && readIndex(j, "s", kMaxStrip, c.strip, error) &&
             readBool(j, c.on, error);
    }
    else if(type == "monitor"){
        c.type = T::MonitorFader;
        ok = readIndex(j, "m", kBuses, c.bus, error) && readLevel(j, c.value, error);
    }
    else if(type == "monitorMute"){
        c.type = T::MonitorMute;
        ok = readIndex(j, "m", kBuses, c.bus, error) && readBool(j, c.on, error);
    }
    else if(type == "live"){
        c.type = T::Live;
        const auto a = j.find("a");
        if(a != j.end() && a->is_string()){
            const std::string name = a->get<std::string>();
            for(size_t i = 0; i < kRemoteLiveActions.size(); ++i){
                if(name == kRemoteLiveActions[i]){
                    c.action = static_cast<int>(i);
                }
            }
        }
        ok = c.action >= 0;
        if(!ok){
            error = "azione LIVE sconosciuta";
        }
    }
    else if(type == "rec"){
        // Avvio e arresto distinti: un tocco ripetuto o arrivato tardi non inverte lo stato.
        c.type = T::Record;
        const auto a = j.find("a");
        const std::string name = a != j.end() && a->is_string() ? a->get<std::string>() : std::string();
        c.on = name == "start";
        ok = c.on || name == "stop";
        if(!ok){
            error = "azione di registrazione sconosciuta";
        }
    }
    else if(type == "metro"){
        c.type = T::Metronome;
        ok = readBool(j, c.on, error);
    }
    else{
        error = "comando sconosciuto: " + type;
    }
    if(ok){
        out = c;
    }
    return ok;
}

// ---------------------------------------------------------------------------
// Indirizzi di rete locali
// ---------------------------------------------------------------------------
namespace {
/**
 * @brief Restituisce il testo in minuscolo, solo per i caratteri ASCII.
 * @param s Testo da elaborare.
 * @return Il testo in minuscolo, solo per i caratteri ASCII.
 */
std::string lowerAscii(std::string s)
{
    for(auto& c : s){
        if(c >= 'A' && c <= 'Z'){
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return s;
}

/**
 * @brief Indica se l'indirizzo è tipico di un hotspot.
 * @param a Testo da esaminare.
 * @return true se l'indirizzo è tipico di un hotspot, altrimenti false.
 */
bool looksLikeHotspot(const std::string& a)
{
    // Hotspot mobile di Windows: 192.168.137.1; NetworkManager (Linux): 10.42.0.1.
    return a == "192.168.137.1" || a == "10.42.0.1";
}
}  // namespace

std::vector<LocalAddress> localIPv4Addresses()
{
    std::vector<LocalAddress> out;
#ifdef _WIN32
    ULONG size = 16 * 1024;
    std::vector<unsigned char> buf;
    ULONG rc = ERROR_BUFFER_OVERFLOW;
    for(int attempt = 0; attempt < 3 && rc == ERROR_BUFFER_OVERFLOW; ++attempt){
        buf.resize(size);
        rc = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                  nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &size);
    }
    if(rc != NO_ERROR){
        return out;
    }
    for(auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()); a; a = a->Next){
        if(a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK){
            continue;
        }
        std::string name;
        if(a->FriendlyName){
            const int n = WideCharToMultiByte(CP_UTF8, 0, a->FriendlyName, -1, nullptr, 0, nullptr, nullptr);
            if(n > 1){
                name.resize(static_cast<size_t>(n - 1));
                WideCharToMultiByte(CP_UTF8, 0, a->FriendlyName, -1, name.data(), n, nullptr, nullptr);
            }
        }
        for(auto* u = a->FirstUnicastAddress; u; u = u->Next){
            if(!u->Address.lpSockaddr || u->Address.lpSockaddr->sa_family != AF_INET){
                continue;
            }
            char txt[INET_ADDRSTRLEN] = {};
            const auto* sin = reinterpret_cast<const sockaddr_in*>(u->Address.lpSockaddr);
            if(!inet_ntop(AF_INET, &sin->sin_addr, txt, sizeof txt)){
                continue;
            }
            const std::string addr = txt;
            if(addr.rfind("169.254.", 0) == 0){
                continue;  // nessun DHCP: non raggiungibile
            }
            out.push_back({addr, name, looksLikeHotspot(addr)});
        }
    }
#else
    ifaddrs* list = nullptr;
    if(getifaddrs(&list) != 0){
        return out;
    }
    for(auto* a = list; a; a = a->ifa_next){
        if(!a->ifa_addr || a->ifa_addr->sa_family != AF_INET){
            continue;
        }
        if(!(a->ifa_flags & IFF_UP) || (a->ifa_flags & IFF_LOOPBACK)){
            continue;
        }
        char txt[INET_ADDRSTRLEN] = {};
        const auto* sin = reinterpret_cast<const sockaddr_in*>(a->ifa_addr);
        if(!inet_ntop(AF_INET, &sin->sin_addr, txt, sizeof txt)){
            continue;
        }
        const std::string addr = txt;
        if(addr.rfind("169.254.", 0) == 0){
            continue;
        }
        out.push_back({addr, a->ifa_name ? a->ifa_name : "", looksLikeHotspot(addr)});
    }
    freeifaddrs(list);
#endif
    // Prima l'hotspot (è quello da usare sul palco), poi gli altri.
    std::stable_sort(out.begin(), out.end(), [](const LocalAddress& a, const LocalAddress& b) { return a.hotspot && !b.hotspot; });
    return out;
}

// ---------------------------------------------------------------------------
// Server
// ---------------------------------------------------------------------------
// Una pagina di un altro sito aperta nel browser del telefono o del PC può
// mandare richieste a questo server: il browser dichiara da dove arrivano
// nell'intestazione Origin, che deve coincidere con l'indirizzo del programma.
bool sameOriginRequest(const std::string& origin, const std::string& host)
{
    if(origin.empty()){
        return true;  // non è un browser, o è una lettura della pagina stessa
    }
    return !host.empty() && lowerAscii(origin) == "http://" + lowerAscii(host);
}

// Senza PIN si risponde solo se il PC è stato chiamato con un indirizzo locale:
// il nome di un sito esterno puntato su questo PC (DNS rebinding) è rifiutato.
bool isLocalHostName(const std::string& hostHeader)
{
    std::string h = lowerAscii(hostHeader);
    if(!h.empty() && h.front() == '['){
        return true;  // indirizzo IPv6
    }
    h = h.substr(0, h.find(':'));
    if(!h.empty() && h.back() == '.'){
        h.pop_back();
    }
    if(h.empty()){
        return false;
    }
    in_addr v4{};
    if(inet_pton(AF_INET, h.c_str(), &v4) == 1){
        return true;
    }
    if(h.find('.') == std::string::npos){
        return true;  // "localhost", nome del PC
    }
    for(const char* suffix : {".local", ".lan", ".home", ".home.arpa", ".internal", ".localdomain", ".fritz.box"}){
        if(h.ends_with(suffix)){
            return true;
        }
    }
    return false;
}

// Codice casuale di 6 cifre dal generatore del sistema operativo.
std::string randomRemotePin()
{
    std::random_device rd;
    std::uniform_int_distribution<int> digit(0, 9);
    std::string pin;
    for(int i = 0; i < 6; ++i){
        pin += static_cast<char>('0' + digit(rd));
    }
    return pin;
}

/**
 * @brief Stato interno del server remoto.
 */
struct RemoteServer::Impl
{
    std::unique_ptr<httplib::Server> svr;
    std::thread thread;
    std::atomic<bool> running{false};
    unsigned port = 0;

    mutable std::mutex mutex;  // protegge tutto ciò che segue
    std::string pin;
    std::string state = "{}";
    std::string score = R"({"status":"NESSUNO SPARTITO"})";
    std::deque<RemoteCommand> queue;
    /**
     * @brief Stato di un indirizzo che ha fatto richieste.
     */
    typedef struct Peer
    {
        Clock::time_point lastSeen{};
        Clock::time_point blockedUntil{};
        int failures = 0;
        bool authorized = false;
        std::string agent;
    } Peer;
    std::map<std::string, Peer> peers;
    // Errori di PIN di tutti gli indirizzi insieme: chi prova i codici cambiando
    // indirizzo di rete viene fermato lo stesso.
    int totalFailures = 0;
    Clock::time_point failuresSince{};
    Clock::time_point allBlockedUntil{};

    /**
     * @brief Invia una risposta JSON.
     * @param res Risposta HTTP.
     * @param status Codice di stato HTTP.
     * @param body Contenuto della risposta.
     */
    static void sendJson(httplib::Response& res, int status, const std::string& body)
    {
        res.status = status;
        res.set_header("Cache-Control", "no-store");
        res.set_content(body, "application/json; charset=utf-8");
    }

    /**
     * @brief Controlla il PIN (intestazione X-ZL8-PIN).
     *
     * Dopo kMaxPinFailures errori l'indirizzo resta bloccato per 30 s.
     * @param req Richiesta HTTP.
     * @param res Risposta HTTP.
     * @return true se la richiesta è autorizzata, altrimenti false.
     */
    bool authorize(const httplib::Request& req, httplib::Response& res)
    {
        const auto now = Clock::now();
        std::lock_guard lk(mutex);
        const auto host = req.get_header_value("Host");
        if(!sameOriginRequest(req.get_header_value("Origin"), host) || (pin.empty() && !isLocalHostName(host))){
            sendJson(res, 403, R"({"error":"Richiesta da un altro sito: rifiutata"})");
            return false;
        }
        if(peers.size() > 256){  // tetto alla memoria: si dimenticano i più vecchi
            auto oldest = std::min_element(peers.begin(), peers.end(), [](const auto& a, const auto& b) {
                return a.second.lastSeen < b.second.lastSeen;
            });
            peers.erase(oldest);
        }
        auto& p = peers[req.remote_addr];
        p.lastSeen = now;
        if(now < p.blockedUntil){
            sendJson(res, 429, R"({"error":"Troppi codici errati: riprova tra 30 secondi"})");
            return false;
        }
        const auto given = req.get_header_value("X-ZL8-PIN");
        if(!pin.empty() && given.empty()){  // non è un tentativo: la pagina chiede il codice
            p.authorized = false;
            sendJson(res, 401, R"({"error":"Serve il codice PIN"})");
            return false;
        }
        // Chi è già entrato con il PIN giusto continua a lavorare.
        if(!pin.empty() && !p.authorized && now < allBlockedUntil){
            sendJson(res, 429, R"({"error":"Troppi codici errati: riprova tra un minuto"})");
            return false;
        }
        if(!pin.empty() && given != pin){
            if(now - failuresSince > std::chrono::minutes(1)){
                failuresSince = now;
                totalFailures = 0;
            }
            if(++totalFailures >= kMaxTotalPinFailures){
                totalFailures = 0;
                allBlockedUntil = now + std::chrono::minutes(1);
            }
            if(++p.failures >= kMaxPinFailures){
                p.failures = 0;
                p.blockedUntil = now + std::chrono::seconds(30);
            }
            p.authorized = false;
            sendJson(res, 401, R"({"error":"Codice PIN errato"})");
            return false;
        }
        p.failures = 0;
        p.authorized = true;
        p.agent = req.get_header_value("User-Agent");
        return true;
    }
};

RemoteServer::RemoteServer()
    : m_impl(std::make_unique<Impl>())
{}
RemoteServer::~RemoteServer()
{
    stop();
}

bool RemoteServer::start(const std::string& host, unsigned port, const std::string& pin, std::string& error)
{
    stop();
    auto& d = *m_impl;
    {
        std::lock_guard lk(d.mutex);
        d.pin = pin;
        d.peers.clear();
        d.queue.clear();
        d.totalFailures = 0;
        d.allBlockedUntil = {};
    }
    d.svr = std::make_unique<httplib::Server>();
    auto& svr = *d.svr;
    svr.set_payload_max_length(64 * 1024);
    svr.set_read_timeout(3, 0);
    svr.set_write_timeout(3, 0);
    svr.set_keep_alive_timeout(3);
    // Connessioni lasciate aperte da altri apparecchi non devono togliere il
    // posto ai telefoni che comandano il mixer.
    svr.new_task_queue = [] { return new httplib::ThreadPool(8, 128); };
    // La pagina non si può inserire in un altro sito e non carica niente da fuori.
    svr.set_default_headers({{"X-Content-Type-Options", "nosniff"},
                             {"X-Frame-Options", "DENY"},
                             {"Referrer-Policy", "no-referrer"},
                             {"Content-Security-Policy",
                              "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; "
                              "img-src 'self' data:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; "
                              "form-action 'none'"}});
    Impl* self = &d;

    svr.Get("/", [](const httplib::Request&, httplib::Response& res) {
        const auto page = remotePageHtml();
        res.set_header("Cache-Control", "no-store");
        res.set_content(std::string(page), "text/html; charset=utf-8");
    });
    // Direttore per i musicisti: sola lettura, senza PIN (nessun comando).
    svr.Get("/direttore", [](const httplib::Request&, httplib::Response& res) {
        res.set_header("Cache-Control", "no-store");
        res.set_content(std::string(conductorPageHtml()), "text/html; charset=utf-8");
    });
    svr.Get("/api/score", [self](const httplib::Request&, httplib::Response& res) {
        std::string body;
        {
            std::lock_guard lk(self->mutex);
            body = self->score;
        }
        Impl::sendJson(res, 200, body);
    });
    svr.Get("/api/info", [self](const httplib::Request&, httplib::Response& res) {
        bool needPin;
        {
            std::lock_guard lk(self->mutex);
            needPin = !self->pin.empty();
        }
        Impl::sendJson(res, 200, json{{"name", "ZOOM L-8 ADVANCED"}, {"version", ZL8_VERSION_STRING}, {"pin", needPin}}.dump());
    });
    svr.Get("/api/state", [self](const httplib::Request& req, httplib::Response& res) {
        if(!self->authorize(req, res)){
            return;
        }
        std::string body;
        {
            std::lock_guard lk(self->mutex);
            body = self->state;
        }
        // Ora del PC al momento della risposta: il telefono ci allinea i battiti del metronomo.
        res.set_header("X-ZL8-Time",
                       std::to_string(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count()));
        Impl::sendJson(res, 200, body);
    });
    svr.Post("/api/cmd", [self](const httplib::Request& req, httplib::Response& res) {
        if(!self->authorize(req, res)){
            return;
        }
        const json j = json::parse(req.body, nullptr, false);
        if(j.is_discarded()){
            Impl::sendJson(res, 400, R"({"error":"JSON non valido"})");
            return;
        }
        std::vector<RemoteCommand> cmds;
        std::string err;
        const auto one = [&](const json& item) {
            RemoteCommand c;
            if(!parseRemoteCommand(item, c, err)){
                return false;
            }
            cmds.push_back(c);
            return true;
        };
        bool ok = true;
        if(j.is_array()){
            if(j.size() > 64){
                Impl::sendJson(res, 400, R"({"error":"troppi comandi in una richiesta, massimo 64"})");
                return;
            }
            for(const auto& item : j){
                ok = ok && one(item);
            }
        }
        else{
            ok = one(j);
        }
        if(!ok){
            Impl::sendJson(res, 400, json{{"error", err}}.dump());
            return;
        }
        {
            std::lock_guard lk(self->mutex);
            if(self->queue.size() + cmds.size() > kMaxQueue){
                Impl::sendJson(res, 503, R"({"error":"programma occupato, riprova"})");
                return;
            }
            self->queue.insert(self->queue.end(), cmds.begin(), cmds.end());
        }
        Impl::sendJson(res, 200, R"({"ok":true})");
    });

    bool bound;
    if(port == 0){
        const int p = svr.bind_to_any_port(host);
        bound = p > 0;
        d.port = bound ? static_cast<unsigned>(p) : 0;
    }
    else{
        bound = svr.bind_to_port(host, static_cast<int>(port));
        d.port = port;
    }
    if(!bound){
        error = "porta " + std::to_string(port) + " occupata o non disponibile";
        d.svr.reset();
        d.port = 0;
        return false;
    }
    d.running = true;
    d.thread = std::thread([&d] {
        d.svr->listen_after_bind();
        d.running = false;
    });
    d.svr->wait_until_ready();
    return true;
}

void RemoteServer::stop()
{
    auto& d = *m_impl;
    if(d.svr){
        d.svr->stop();
    }
    if(d.thread.joinable()){
        d.thread.join();
    }
    d.svr.reset();
    d.running = false;
    d.port = 0;
}

bool RemoteServer::running() const
{
    return m_impl->running;
}
unsigned RemoteServer::port() const
{
    return m_impl->port;
}

void RemoteServer::publishState(std::string json)
{
    std::lock_guard lk(m_impl->mutex);
    m_impl->state = std::move(json);
}

void RemoteServer::publishScore(std::string json)
{
    std::lock_guard lk(m_impl->mutex);
    m_impl->score = std::move(json);
}

std::vector<RemoteCommand> RemoteServer::takeCommands()
{
    std::lock_guard lk(m_impl->mutex);
    std::vector<RemoteCommand> out(m_impl->queue.begin(), m_impl->queue.end());
    m_impl->queue.clear();
    return out;
}

std::vector<RemoteServer::Client> RemoteServer::recentClients(double seconds) const
{
    std::vector<Client> out;
    const auto now = Clock::now();
    std::lock_guard lk(m_impl->mutex);
    for(const auto& [addr, p] : m_impl->peers){
        const double ago = std::chrono::duration<double>(now - p.lastSeen).count();
        if(p.authorized && ago <= seconds){
            out.push_back({addr, p.agent, ago});
        }
    }
    return out;
}

}  // namespace zl8
