// ZOOM L-8 ADVANCED - rilevamento dei dispositivi audio (RtAudio).
// I modelli di mixer e i loro canali stanno in MixerCatalog.cpp.
#include <atomic>
#include "AudioApp.h"

#include <RtAudio.h>

#include <algorithm>
#include <cctype>
#include <utility>

namespace zl8 {

namespace {

/**
 * @brief Restituisce il testo in minuscolo.
 * @param s Testo da elaborare.
 * @return Il testo in minuscolo.
 */
std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// Ordine di preferenza per "auto": ASIO (Windows, bassa latenza), JACK
// (Linux con JACK o PipeWire), ALSA, WASAPI, PulseAudio.
constexpr const char* kApiPriority[] = {"asio", "jack", "alsa", "wasapi", "pulse", "core", "ds", "oss"};

/**
 * @brief Restituisce la preferenza del dispositivo nella scelta automatica.
 *
 * Preferenza nella scelta automatica (0 = non nel catalogo o senza ingressi).
 * @param d Dispositivo da valutare.
 * @return La preferenza del dispositivo nella scelta automatica.
 */
int mixerRank(const AudioDeviceInfo& d)
{
    if(!d.mixer || d.inputs == 0){
        return 0;
    }
    switch(d.mixer->kind){
        case DeviceKind::LiveTrak: return 3;
        case DeviceKind::Interface:
        case DeviceKind::Recorder: return 2;
        case DeviceKind::OtherBrand: return 1;
    }
    return 0;
}

}  // namespace

std::vector<std::string> ZoomL8Device::compiledApis()
{
    std::vector<RtAudio::Api> apis;
    RtAudio::getCompiledApi(apis);
    std::vector<std::string> names;
    for(auto a : apis){
        if(a == RtAudio::RTAUDIO_DUMMY){
            continue;
        }
        names.push_back(RtAudio::getApiName(a));
    }
    std::stable_sort(names.begin(), names.end(), [](const std::string& x, const std::string& y) {
        auto rank = [](const std::string& n) {
            for(size_t i = 0; i < std::size(kApiPriority); ++i){
                if(n == kApiPriority[i]){
                    return i;
                }
            }
            return std::size(kApiPriority);
        };
        return rank(x) < rank(y);
    });
    return names;
}

std::string ZoomL8Device::resolveApi(const std::string& api)
{
    const auto apis = compiledApis();
    if(api != "auto" && api != "demo"){
        if(std::find(apis.begin(), apis.end(), api) != apis.end()){
            return api;
        }
        return {};
    }
    // API in cui il mixer mostra più ingressi (su Windows ASIO dà tutti i
    // canali, WASAPI spesso solo due); in mancanza, prima API con dispositivi.
    std::string firstWithDevices, best;
    std::pair<int, unsigned> bestScore{0, 0};
    for(const auto& a : apis){
        std::string err;
        auto devs = listDevices(a, err);
        if(devs.empty()){
            continue;
        }
        if(auto mx = findMixer(devs)){
            const std::pair<int, unsigned> score{mixerRank(*mx), mx->inputs};
            if(score > bestScore){
                bestScore = score;
                best = a;
            }
        }
        if(firstWithDevices.empty()){
            firstWithDevices = a;
        }
    }
    return best.empty() ? firstWithDevices : best;
}

std::vector<AudioDeviceInfo> ZoomL8Device::listDevices(const std::string& api, std::string& error)
{
    std::vector<AudioDeviceInfo> out;
    const RtAudio::Api a = RtAudio::getCompiledApiByName(api);
    if(a == RtAudio::UNSPECIFIED){
        error = "API audio '" + api + "' non disponibile in questa build";
        return out;
    }
    std::string lastError;
    RtAudio rt(a, [&lastError](RtAudioErrorType, const std::string& text) { lastError = text; });
    rt.showWarnings(false);
    for(unsigned id : rt.getDeviceIds()){
        RtAudio::DeviceInfo info = rt.getDeviceInfo(id);
        if(info.name.empty()){
            continue;
        }
        AudioDeviceInfo d;
        d.id = id;
        d.name = info.name;
        d.inputs = info.inputChannels;
        d.outputs = info.outputChannels;
        d.sampleRates = info.sampleRates;
        d.preferredSampleRate = info.preferredSampleRate;
        d.defaultInput = info.isDefaultInput;
        d.defaultOutput = info.isDefaultOutput;
        d.mixer = detectMixer(info.name);
        out.push_back(std::move(d));
    }
    if(out.empty() && !lastError.empty()){
        error = lastError;
    }
    return out;
}

std::optional<AudioDeviceInfo> ZoomL8Device::findMixer(const std::vector<AudioDeviceInfo>& devices)
{
    const AudioDeviceInfo* best = nullptr;
    for(const auto& d : devices){
        const int r = mixerRank(d);
        if(r > 0 && (!best || std::pair(r, d.inputs) > std::pair(mixerRank(*best), best->inputs))){
            best = &d;
        }
    }
    return best ? std::optional(*best) : std::nullopt;
}

std::optional<AudioDeviceInfo> ZoomL8Device::findByName(const std::vector<AudioDeviceInfo>& devices,
                                                        const std::string& name, bool wantInput)
{
    auto usable = [&](const AudioDeviceInfo& d) { return wantInput ? d.inputs > 0 : d.outputs > 0; };
    if(name.empty()){
        for(const auto& d : devices){
            if(usable(d) && (wantInput ? d.defaultInput : d.defaultOutput)){
                return d;
            }
        }
        for(const auto& d : devices){
            if(usable(d)){
                return d;
            }
        }
        return std::nullopt;
    }
    for(const auto& d : devices){
        if(usable(d) && d.name == name){
            return d;
        }
    }
    // Poi il nome come parola intera ("L-8" non trova "USB L-80 Interface").
    const std::string n = lower(name);
    for(const auto& d : devices){
        if(usable(d) && hasWord(lower(d.name), n)){
            return d;
        }
    }
    return std::nullopt;
}

}  // namespace zl8

// ===========================================================================
// Aggiornamenti da GitHub
// ===========================================================================
#if defined(_WIN32)
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <nlohmann/json.hpp>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace zl8 {

#if defined(_WIN32)
namespace {
/**
 * @brief Restituisce il testo UTF-8 convertito in caratteri estesi.
 * @param s Testo da elaborare.
 * @return Il testo UTF-8 convertito in caratteri estesi.
 */
std::wstring widen(const std::string& s)
{
    if(s.empty()){
        return {};
    }
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}
/**
 * @brief Racchiude un argomento fra virgolette quando serve.
 *
 * Quoting di un argomento per CommandLineToArgvW / CRT.
 * @param a Argomento da citare.
 * @return Argomento pronto per la riga di comando.
 */
std::wstring quoteArg(const std::wstring& a)
{
    if(!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos){
        return a;
    }
    std::wstring out = L"\"";
    size_t backslashes = 0;
    for(wchar_t c : a){
        if(c == L'\\'){
            ++backslashes;
        }
        else if(c == L'"'){
            out.append(backslashes * 2 + 1, L'\\');
            out += c;
            backslashes = 0;
        }
        else{
            out.append(backslashes, L'\\');
            out += c;
            backslashes = 0;
        }
    }
    out.append(backslashes * 2, L'\\');
    out += L'"';
    return out;
}
/**
 * @brief Cerca il percorso completo di un programma.
 *
 * Percorso completo di un programma. CreateProcess da solo cercherebbe "git" e "curl" prima nella
 * cartella del programma e in quella corrente, dove un file con quel nome verrebbe eseguito: qui
 * valgono solo la cartella di sistema e le cartelle assolute del PATH.
 * @param name Nome del programma.
 * @return Percorso del programma, vuoto se non trovato.
 */
std::wstring programOnPath(const std::wstring& name)
{
    if(name.find_first_of(L"\\/:") != std::wstring::npos){
        return name;
    }
    std::wstring dirs(32768, L'\0');
    dirs.resize(GetSystemDirectoryW(dirs.data(), static_cast<UINT>(dirs.size())));
    std::wstring path(32768, L'\0');
    const DWORD n = GetEnvironmentVariableW(L"PATH", path.data(), static_cast<DWORD>(path.size()));
    path.resize(n < path.size() ? n : 0);
    dirs += L";" + path;
    for(size_t at = 0; at <= dirs.size();){
        const size_t end = std::min(dirs.find(L';', at), dirs.size());
        std::wstring dir = dirs.substr(at, end - at);
        at = end + 1;
        std::erase(dir, L'"');
        const std::filesystem::path d(dir);
        if(!d.is_absolute()){
            continue;
        }
        auto file = d / name;
        if(!file.has_extension()){
            file += L".exe";
        }
        std::error_code ec;
        if(std::filesystem::is_regular_file(file, ec)){
            return file.wstring();
        }
    }
    return {};
}
}  // namespace

bool runProgram(const std::vector<std::string>& args, std::string& output, int& exitCode, std::string& error,
                bool lowPriority)
{
    output.clear();
    exitCode = -1;
    if(args.empty()){
        error = "nessun comando";
        return false;
    }
    std::wstring cmd;
    for(const auto& a : args){
        cmd += (cmd.empty() ? L"" : L" ") + quoteArg(widen(a));
    }
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if(!CreatePipe(&rd, &wr, &sa, 0)){
        error = "CreatePipe non riuscita";
        return false;
    }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nullptr;
    si.hStdOutput = wr;
    si.hStdError = wr;
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');
    const std::wstring exe = programOnPath(widen(args[0]));
    if(exe.empty()){
        CloseHandle(rd);
        CloseHandle(wr);
        error = "impossibile avviare " + args[0] + " (non installato o non nel PATH)";
        return false;
    }
    const DWORD flags = CREATE_NO_WINDOW | (lowPriority ? BELOW_NORMAL_PRIORITY_CLASS : 0);
    const BOOL ok = CreateProcessW(exe.c_str(), buf.data(), nullptr, nullptr, TRUE, flags, nullptr, nullptr, &si, &pi);
    CloseHandle(wr);
    if(!ok){
        CloseHandle(rd);
        error = "impossibile avviare " + args[0] + " (non installato o non nel PATH)";
        return false;
    }
    char chunk[4096];
    DWORD n = 0;
    while(ReadFile(rd, chunk, sizeof chunk, &n, nullptr) && n > 0){
        output.append(chunk, n);
    }
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    exitCode = static_cast<int>(code);
    return true;
}
#else
bool runProgram(const std::vector<std::string>& args, std::string& output, int& exitCode, std::string& error,
                bool lowPriority)
{
    output.clear();
    exitCode = -1;
    if(args.empty()){
        error = "nessun comando";
        return false;
    }
    int fd[2];
    int failPipe[2];  // segnala un execvp fallito
    if(pipe(fd) != 0 || pipe(failPipe) != 0){
        error = std::string("pipe: ") + std::strerror(errno);
        return false;
    }
    fcntl(failPipe[1], F_SETFD, FD_CLOEXEC);
    std::vector<char*> argv;
    for(const auto& a : args){
        argv.push_back(const_cast<char*>(a.c_str()));
    }
    argv.push_back(nullptr);
    const pid_t pid = fork();
    if(pid < 0){
        error = std::string("fork: ") + std::strerror(errno);
        return false;
    }
    if(pid == 0){
        close(fd[0]);
        close(failPipe[0]);
        dup2(fd[1], STDOUT_FILENO);
        dup2(fd[1], STDERR_FILENO);
        const int devnull = open("/dev/null", O_RDONLY);
        if(devnull >= 0){
            dup2(devnull, STDIN_FILENO);
        }
        if(lowPriority){
            (void)!nice(10);  // la compilazione non deve togliere CPU all'audio
        }
        execvp(argv[0], argv.data());
        const char c = 1;
        (void)!write(failPipe[1], &c, 1);
        _exit(127);
    }
    close(fd[1]);
    close(failPipe[1]);
    char chunk[4096];
    ssize_t n;
    while((n = read(fd[0], chunk, sizeof chunk)) > 0 || (n < 0 && errno == EINTR)){
        if(n > 0){
            output.append(chunk, static_cast<size_t>(n));
        }
    }
    close(fd[0]);
    char c = 0;
    const bool execFailed = read(failPipe[0], &c, 1) == 1;
    close(failPipe[0]);
    int status = 0;
    while(waitpid(pid, &status, 0) < 0 && errno == EINTR){
    }
    if(execFailed){
        error = "impossibile avviare " + args[0] + " (non installato o non nel PATH)";
        return false;
    }
    exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    return true;
}
#endif

bool httpGet(const std::string& url, std::string& body, int& httpStatus, std::string& error)
{
    body.clear();
    httpStatus = 0;
    std::string out;
    int code = -1;
    // L'API di GitHub richiede uno User-Agent; il codice HTTP arriva in coda.
    const std::vector<std::string> args = {"curl", "-sS", "-L", "--proto", "=https", "--max-time", "20",
                                           "--max-filesize", "20000000",
                                           "-H", "Accept: application/vnd.github+json",
                                           "-H", "User-Agent: ZoomL8Advanced-update-check",
                                           "-w", "\n%{http_code}", url};
    if(!runProgram(args, out, code, error)){
        return false;
    }
    if(code != 0){
        while(!out.empty() && (out.back() == '\n' || out.back() == '\r')){
            out.pop_back();
        }
        const auto nl = out.rfind('\n');
        error = "rete non raggiungibile (curl: " + (nl == std::string::npos ? out : out.substr(0, nl)) + ")";
        return false;
    }
    const auto nl = out.rfind('\n');
    if(nl == std::string::npos){
        error = "risposta non valida";
        return false;
    }
    httpStatus = std::atoi(out.c_str() + nl + 1);
    body = out.substr(0, nl);
    return true;
}

int compareVersions(const std::string& a, const std::string& b)
{
    auto parts = [](const std::string& s) {
        std::vector<long> v;
        size_t i = (!s.empty() && (s[0] == 'v' || s[0] == 'V')) ? 1 : 0;
        while(i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))){
            long n = 0;
            while(i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))){
                n = std::min(99'999'999L, n * 10 + (s[i++] - '0'));
            }
            v.push_back(n);
            if(i < s.size() && s[i] == '.'){
                ++i;
            }
            else{
                break;
            }
        }
        return v;
    };
    auto x = parts(a), y = parts(b);
    const size_t n = std::max(x.size(), y.size());
    x.resize(n, 0);
    y.resize(n, 0);
    for(size_t i = 0; i < n; ++i){
        if(x[i] != y[i]){
            return x[i] < y[i] ? -1 : 1;
        }
    }
    return 0;
}

namespace {
/**
 * @brief Restituisce un campo di testo JSON, vuoto se manca o non è valido.
 * @param j Oggetto JSON.
 * @param key Nome del campo.
 * @return Un campo di testo JSON, vuoto se manca o non è valido.
 */
std::string textField(const nlohmann::json& j, const char* key)
{
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}
}  // namespace

bool parseCompareResponse(std::string_view text, UpdateInfo& out, std::string& error)
{
    const auto j = nlohmann::json::parse(text.begin(), text.end(), nullptr, false);
    if(j.is_discarded() || !j.is_object() || !j.contains("status")){
        error = "risposta di GitHub non riconosciuta";
        return false;
    }
    // Campi del tipo sbagliato = assenti (json::value lancerebbe un'eccezione nel thread di verifica).
    const std::string status = textField(j, "status");
    const auto ahead = j.find("ahead_by");
    out.aheadBy = ahead != j.end() && ahead->is_number_integer() ? ahead->get<int>() : 0;
    out.commits.clear();
    if(auto it = j.find("commits"); it != j.end() && it->is_array()){
        for(const auto& c : *it){
            if(!c.is_object() || !c.contains("commit") || !c["commit"].is_object()){
                continue;
            }
            std::string msg = textField(c["commit"], "message");
            msg = msg.substr(0, msg.find('\n'));
            out.commits.insert(out.commits.begin(), msg);  // GitHub: dal più vecchio
        }
    }
    if(const auto page = textField(j, "html_url"); !page.empty()){
        out.pageUrl = page;
    }
    // "ahead": il branch ha commit nuovi; "diverged": nuovi commit e anche
    // commit locali non pubblicati; "identical"/"behind": niente di nuovo.
    out.available = (status == "ahead" || status == "diverged") && out.aheadBy > 0;
    return true;
}

bool parseReleaseResponse(std::string_view text, std::string& tag, std::string& url, std::string& error)
{
    const auto j = nlohmann::json::parse(text.begin(), text.end(), nullptr, false);
    if(j.is_discarded() || !j.is_object() || !j.contains("tag_name")){
        error = "risposta di GitHub non riconosciuta";
        return false;
    }
    tag = textField(j, "tag_name");
    url = textField(j, "html_url");
    return true;
}

namespace {
std::atomic<const char*> g_shutdownStage{""};
}
void setShutdownStage(const char* stage)
{
    g_shutdownStage.store(stage ? stage : "");
}
const char* shutdownStage()
{
    return g_shutdownStage.load();
}

UpdateInfo checkForUpdates(const std::string& repository, const BuildInfo& build)
{
    UpdateInfo info;
    const std::string api = "https://api.github.com/repos/" + repository;
    info.pageUrl = "https://github.com/" + repository;
    std::string body, err;
    int status = 0;
    bool compared = false;
    if(!build.commit.empty()){
        std::vector<std::string> branches;
        if(!build.branch.empty() && build.branch != "HEAD"){
            branches.push_back(build.branch);
        }
        if(build.branch != "main"){
            branches.push_back("main");  // branch unito e cancellato
        }
        for(const auto& br : branches){
            if(compared){
                break;
            }
            if(!httpGet(api + "/compare/" + build.commit + "..." + br, body, status, err)){
                info.error = err;
                info.summary = "Verifica non riuscita: " + err;
                return info;
            }
            if(status == 200){
                if(!parseCompareResponse(body, info, err)){
                    info.error = err;
                    break;
                }
                info.checked = true;
                info.comparedWith = br;
                compared = true;
                break;
            }
            if(status == 403 || status == 429){
                info.error = "limite di richieste dell'API di GitHub raggiunto: riprova più tardi";
                info.summary = "Verifica non riuscita: " + info.error;
                return info;
            }
            if(status == 404){
                info.notPublished = true;  // commit o branch assenti: prova il successivo
            }
        }
        if(compared){
            info.notPublished = false;
        }
    }
    // Ultima release (se esiste: 404 = nessuna release pubblicata).
    if(httpGet(api + "/releases/latest", body, status, err)){
        if(status == 200){
            std::string url;
            if(parseReleaseResponse(body, info.latestRelease, url, err)){
                info.checked = true;
                if(compareVersions(info.latestRelease, build.version) > 0){
                    info.newerRelease = true;
                    info.available = true;
                    if(!url.empty() && info.aheadBy == 0){
                        info.pageUrl = url;
                    }
                }
            }
        }
        else if(status == 404){
            info.checked = info.checked || compared;
        }
    }
    else if(!compared){
        info.error = err;
    }

    std::ostringstream s;
    if(compared && !build.branch.empty() && build.branch != "HEAD" && info.comparedWith != build.branch){
        s << "Il branch " << build.branch << " non è su GitHub: confronto con " << info.comparedWith << ". ";
    }
    if(!info.checked){
        s << "Verifica non riuscita: " << (info.error.empty() ? "GitHub non ha risposto" : info.error);
    }
    else if(info.available){
        if(info.aheadBy > 0){
            s << info.aheadBy << (info.aheadBy == 1 ? " modifica nuova" : " modifiche nuove") << " su GitHub (branch "
              << info.comparedWith << ")";
        }
        if(info.newerRelease){
            s << (info.aheadBy > 0 ? "; " : "") << "nuova versione " << info.latestRelease;
        }
    }
    else if(info.notPublished){
        s << "La versione compilata contiene commit non presenti su GitHub: nessun confronto possibile.";
    }
    else{
        s << "Il programma è aggiornato";
        if(!info.comparedWith.empty()){
            s << " (branch " << info.comparedWith << ")";
        }
        s << ".";
    }
    if(build.localChanges && info.checked){
        s << "  Nota: i sorgenti compilati avevano modifiche locali.";
    }
    info.summary = s.str();
    return info;
}

bool pullSources(const std::string& sourceDir, std::string& output, std::string& error)
{
    if(sourceDir.empty()){
        error = "cartella dei sorgenti sconosciuta";
        return false;
    }
    int code = -1;
    if(!runProgram({"git", "-C", sourceDir, "pull", "--ff-only"}, output, code, error)){
        return false;
    }
    if(code != 0){
        error = "git pull non riuscito (modifiche locali o storia diversa): " + output;
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Ricompilazione e riavvio dopo un aggiornamento
// ---------------------------------------------------------------------------
std::filesystem::path currentExecutable()
{
#ifdef _WIN32
    std::wstring buf(32768, L'\0');
    const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if(n == 0 || n >= buf.size()){
        return {};
    }
    buf.resize(n);
    return std::filesystem::path(buf);
#else
    std::error_code ec;
    auto p = std::filesystem::read_symlink("/proc/self/exe", ec);
    return ec ? std::filesystem::path() : p;
#endif
}

std::filesystem::path oldExecutablePath(const std::filesystem::path& exe)
{
    auto p = exe;
    p += ".old";
    return p;
}

void removeOldExecutable(const std::filesystem::path& exe)
{
    if(exe.empty()){
        return;
    }
    std::error_code ec;
    std::filesystem::remove(oldExecutablePath(exe), ec);  // ancora in uso: si riprova al prossimo avvio
}

namespace {
/**
 * @brief Indica se un percorso sta dentro una cartella.
 *
 * true se 'p' sta dentro 'dir' (percorsi resi assoluti e normalizzati).
 * @param p Percorso da elaborare.
 * @param dir Cartella da usare.
 * @return true se un percorso sta dentro una cartella, altrimenti false.
 */
bool isInside(const std::filesystem::path& p, const std::filesystem::path& dir)
{
    std::error_code ec;
    const auto a = std::filesystem::weakly_canonical(p, ec);
    const auto b = std::filesystem::weakly_canonical(dir, ec);
    const auto rel = a.lexically_relative(b);
    return !rel.empty() && *rel.begin() != "..";
}

/**
 * @brief Restituisce le ultime righe di un testo.
 * @param text Testo da elaborare.
 * @param n Numero di righe.
 * @return Le ultime righe di un testo.
 */
std::string lastLines(const std::string& text, size_t n)
{
    size_t pos = text.size();
    while(pos > 0 && (text[pos - 1] == '\n' || text[pos - 1] == '\r')){
        --pos;
    }
    size_t start = pos;
    for(size_t k = 0; k < n && start > 0; ++k){
        start = text.rfind('\n', start - 1);
        if(start == std::string::npos){
            start = 0;
            break;
        }
    }
    return text.substr(start, pos - start);
}
}  // namespace

std::vector<std::string> rebuildCommand(const BuildInfo& b)
{
    std::vector<std::string> args = {b.cmakeCommand.empty() ? std::string("cmake") : b.cmakeCommand, "--build",
                                     b.binaryDir, "--target", "ZoomL8Advanced", "--parallel"};
    if(!b.buildConfig.empty()){
        args.push_back("--config");
        args.push_back(b.buildConfig);
    }
    return args;
}

bool rebuildProgram(const BuildInfo& b, const std::filesystem::path& exe, std::string& output, std::string& error)
{
    namespace fs = std::filesystem;
    output.clear();
    std::error_code ec;
    if(b.binaryDir.empty() || !fs::exists(fs::path(b.binaryDir) / "CMakeCache.txt", ec)){
        error = "cartella di compilazione non trovata (" + b.binaryDir + "): compila a mano con CMake";
        return false;
    }
    auto cmd = rebuildCommand(b);
    if(!b.cmakeCommand.empty() && !fs::exists(b.cmakeCommand, ec)){
        cmd[0] = "cmake";  // CMake spostato: quello del PATH
    }
    const bool inBuild = !exe.empty() && isInside(exe, b.binaryDir);
#ifdef _WIN32
    // Windows non sovrascrive un .exe in esecuzione ma lo lascia rinominare:
    // il programma in uso diventa .old e il linker scrive quello nuovo.
    const fs::path old = oldExecutablePath(exe);
    bool renamed = false;
    if(inBuild && fs::exists(exe, ec)){
        fs::remove(old, ec);
        fs::rename(exe, old, ec);
        if(ec){
            error = "impossibile rinominare " + exe.string() + ": " + ec.message();
            return false;
        }
        renamed = true;
    }
#endif
    int code = -1;
    std::string out;
    const bool started = runProgram(cmd, out, code, error, true);
    output += out;
    if(!started || code != 0){
#ifdef _WIN32
        if(renamed && !fs::exists(exe, ec)){
            fs::rename(old, exe, ec);  // si torna al programma di prima
        }
#endif
        if(started){
            error = "compilazione non riuscita:\n" + lastLines(out, 12);
        }
        return false;
    }
    if(!inBuild && !exe.empty()){
        // Programma installato (cmake --install): si reinstalla nella stessa
        // cartella, es. ~/.local/bin/ZoomL8Advanced -> prefisso ~/.local.
        const fs::path prefix = exe.parent_path().filename() == "bin" ? exe.parent_path().parent_path() : exe.parent_path();
        std::vector<std::string> inst = {cmd[0], "--install", b.binaryDir, "--prefix", prefix.string(), "--component",
                                         "ZoomL8Advanced"};
        if(!b.buildConfig.empty()){
            inst.push_back("--config");
            inst.push_back(b.buildConfig);
        }
        const bool ok = runProgram(inst, out, code, error, true);
        output += "\n" + out;
        if(!ok || code != 0){
            if(ok){
                error = "installazione in " + prefix.string() + " non riuscita (permessi? per /usr/local serve: sudo cmake --install " +
                        b.binaryDir + "):\n" + lastLines(out, 6);
            }
            return false;
        }
    }
    return true;
}

bool launchDetached(const std::filesystem::path& exe, std::string& error)
{
    if(exe.empty()){
        error = "percorso del programma sconosciuto";
        return false;
    }
#ifdef _WIN32
    std::wstring cmd = quoteArg(exe.wstring());
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    const std::wstring dir = exe.parent_path().wstring();
    if(!CreateProcessW(exe.wstring().c_str(), buf.data(), nullptr, nullptr, FALSE,
                       DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP, nullptr, dir.c_str(), &si, &pi)){
        error = "impossibile avviare " + exe.string();
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
#else
    // Doppio fork: il nuovo programma non resta figlio di quello che si chiude.
    const pid_t pid = fork();
    if(pid < 0){
        error = std::string("fork: ") + std::strerror(errno);
        return false;
    }
    if(pid == 0){
        setsid();
        if(fork() != 0){
            _exit(0);
        }
        const std::string path = exe.string();
        if(chdir(exe.parent_path().c_str()) != 0){
        }
        char* argv[] = {const_cast<char*>(path.c_str()), nullptr};
        execv(path.c_str(), argv);
        _exit(127);
    }
    int status = 0;
    while(waitpid(pid, &status, 0) < 0 && errno == EINTR){
    }
    return true;
#endif
}

}  // namespace zl8
