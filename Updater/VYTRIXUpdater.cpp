// VYTRIXUpdater.exe — instala uma atualização já descarregada, sem janela e sem consola.
//
// Uso (apenas a aplicação VYTRIX deve chamar isto):
//   VYTRIXUpdater.exe --zip <pacote.zip> --sha256 <hex64> --size <bytes> --version <semver>
//                     --pid <pid da app> --log <ficheiro.log>
//
// A pasta de instalação é SEMPRE a pasta onde este executável está (nunca vem de argumentos).
// O pacote é lido uma única vez para memória, verificado (tamanho + SHA-256 + estrutura) e só depois
// extraído diretamente para a pasta de instalação (sem passar por pastas temporárias graváveis
// pelo utilizador, o que evita corridas quando o updater corre elevado).
#include "Update/Sha256.h"
#include "Update/SemVer.h"
#include "Update/UpdateInstaller.h"
#include "Update/UpdatePolicy.h"
#include "Update/ZipPackage.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace vytrix::update;
namespace fs = std::filesystem;

namespace {

constexpr wchar_t kServiceName[] = L"VYTRIXService";

struct Args
{
    fs::path zip, log;
    std::string sha256, version;
    std::uint64_t size = 0;
    DWORD pid = 0;
};

fs::path g_log;

std::string narrow(const std::wstring &w)
{
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

void logLine(const std::string &text)
{
    if (g_log.empty()) return;
    std::ofstream out(g_log, std::ios::app | std::ios::binary);
    if (!out) return;
    const std::time_t t = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", std::localtime(&t));
    out << stamp << "  " << text << "\r\n";
}

bool isElevated()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION e{};
    DWORD got = 0;
    const bool ok = GetTokenInformation(token, TokenElevation, &e, sizeof e, &got) && e.TokenIsElevated;
    CloseHandle(token);
    return ok;
}

bool isHex64(const std::string &s)
{
    if (s.size() != 64) return false;
    for (char c : s) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    return true;
}

bool parseArgs(Args *a, std::string *error)
{
    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) { *error = "Argumentos ilegíveis."; return false; }
    bool haveZip = false, haveSha = false, haveSize = false, haveVer = false, havePid = false, haveLog = false;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::wstring key = argv[i], value = argv[i + 1];
        if (key == L"--zip") { a->zip = value; haveZip = true; }
        else if (key == L"--sha256") { a->sha256 = narrow(value); haveSha = true; }
        else if (key == L"--size") { try { a->size = std::stoull(value); haveSize = true; } catch (...) {} }
        else if (key == L"--version") { a->version = narrow(value); haveVer = true; }
        else if (key == L"--pid") { try { a->pid = static_cast<DWORD>(std::stoul(value)); havePid = true; } catch (...) {} }
        else if (key == L"--log") { a->log = value; haveLog = true; }
        else { *error = "Argumento desconhecido."; LocalFree(argv); return false; }
    }
    LocalFree(argv);
    if (!(haveZip && haveSha && haveSize && haveVer && havePid && haveLog)) { *error = "Argumentos em falta."; return false; }
    if (argc != 13) { *error = "Número de argumentos inválido."; return false; }
    if (!a->zip.is_absolute() || !a->log.is_absolute()) { *error = "Os caminhos têm de ser absolutos."; return false; }
    std::wstring ext = a->zip.extension().wstring();
    for (auto &c : ext) c = static_cast<wchar_t>(towlower(c));
    if (ext != L".zip") { *error = "O pacote tem de ser um .zip."; return false; }
    std::wstring lext = a->log.extension().wstring();
    for (auto &c : lext) c = static_cast<wchar_t>(towlower(c));
    if (lext != L".log") { *error = "O registo tem de ser um .log."; return false; }
    if (!isHex64(a->sha256)) { *error = "SHA-256 inválido."; return false; }
    if (a->size == 0 || a->size > 1024ull * 1024 * 1024) { *error = "Tamanho inválido."; return false; }
    SemVer v;
    if (!parseSemVer(a->version, &v)) { *error = "Versão inválida."; return false; }
    if (a->pid == 0 || a->pid == GetCurrentProcessId()) { *error = "PID inválido."; return false; }
    a->sha256 = toLowerAscii(a->sha256);
    return true;
}

std::string jsonEscape(const std::string &s)
{
    std::string o;
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += static_cast<char>(c); }
        else if (c < 0x20) o += ' ';
        else o += static_cast<char>(c);
    }
    return o;
}

void writeResult(const fs::path &dir, bool ok, bool rolledBack, const std::string &version, const std::string &error)
{
    std::ofstream out(dir / "update-result.json", std::ios::binary | std::ios::trunc);
    out << "{\"ok\":" << (ok ? "true" : "false") << ",\"rolledBack\":" << (rolledBack ? "true" : "false")
        << ",\"version\":\"" << jsonEscape(version) << "\",\"error\":\"" << jsonEscape(error) << "\"}";
}

bool fileExistsFlag(const fs::path &dir, const char *name)
{
    std::error_code ec;
    return fs::exists(dir / name, ec);
}

void touchFlag(const fs::path &dir, const char *name)
{
    std::ofstream(dir / name, std::ios::binary | std::ios::trunc) << "1";
}

bool waitForProcess(DWORD pid, DWORD timeoutMs)
{
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!h) return GetLastError() == ERROR_INVALID_PARAMETER;   // já não existe
    const DWORD r = WaitForSingleObject(h, timeoutMs);
    CloseHandle(h);
    return r == WAIT_OBJECT_0;
}

bool readWholeFile(const fs::path &path, std::vector<unsigned char> *out, std::string *error)
{
    // Partilha só leitura: ninguém consegue alterar o pacote enquanto o lemos.
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { *error = "Não foi possível abrir o pacote."; return false; }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size) || size.QuadPart <= 0 || size.QuadPart > 1024ll * 1024 * 1024) {
        CloseHandle(h); *error = "Tamanho do pacote inválido."; return false;
    }
    out->resize(static_cast<size_t>(size.QuadPart));
    size_t done = 0;
    while (done < out->size()) {
        DWORD got = 0;
        const DWORD want = static_cast<DWORD>(std::min<size_t>(out->size() - done, 16u * 1024 * 1024));
        if (!ReadFile(h, out->data() + done, want, &got, nullptr) || got == 0) {
            CloseHandle(h); *error = "Leitura do pacote incompleta."; return false;
        }
        done += got;
    }
    CloseHandle(h);
    return true;
}

// ---- serviço privilegiado ----
struct ServiceState { bool installed = false; bool wasRunning = false; };

bool waitServiceState(SC_HANDLE svc, DWORD wanted, DWORD timeoutMs)
{
    const DWORD start = GetTickCount();
    for (;;) {
        SERVICE_STATUS_PROCESS s{};
        DWORD needed = 0;
        if (!QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&s), sizeof s, &needed)) return false;
        if (s.dwCurrentState == wanted) return true;
        if (GetTickCount() - start > timeoutMs) return false;
        Sleep(300);
    }
}

ServiceState stopServiceIfRunning(bool *stopFailed)
{
    ServiceState st;
    *stopFailed = false;
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return st;
    SC_HANDLE svc = OpenServiceW(scm, kServiceName, SERVICE_QUERY_STATUS | SERVICE_STOP | SERVICE_START);
    if (!svc) {
        const DWORD err = GetLastError();
        if (err == ERROR_ACCESS_DENIED) { st.installed = true; *stopFailed = true; }   // existe mas não temos direitos
        CloseServiceHandle(scm);
        return st;
    }
    st.installed = true;
    SERVICE_STATUS_PROCESS s{};
    DWORD needed = 0;
    if (QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&s), sizeof s, &needed) &&
        s.dwCurrentState != SERVICE_STOPPED) {
        st.wasRunning = true;
        SERVICE_STATUS ss{};
        ControlService(svc, SERVICE_CONTROL_STOP, &ss);
        if (!waitServiceState(svc, SERVICE_STOPPED, 40000)) { *stopFailed = true; logLine("O serviço VYTRIX não parou a tempo."); }
        else logLine("Serviço VYTRIX parado.");
    }
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return st;
}

void startServiceAgain()
{
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return;
    SC_HANDLE svc = OpenServiceW(scm, kServiceName, SERVICE_QUERY_STATUS | SERVICE_START);
    if (svc) {
        if (StartServiceW(svc, 0, nullptr) || GetLastError() == ERROR_SERVICE_ALREADY_RUNNING) {
            logLine(waitServiceState(svc, SERVICE_RUNNING, 30000) ? "Serviço VYTRIX iniciado." : "O serviço VYTRIX não confirmou o arranque.");
        } else {
            logLine("Não foi possível iniciar o serviço VYTRIX (erro " + std::to_string(GetLastError()) + ").");
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
}

// Lança a aplicação sem janela de consola. Se o updater está elevado, pede ao Explorer para a abrir,
// para a app voltar a correr com os direitos normais do utilizador (e não como administrador).
bool launchApp(const fs::path &exe)
{
    const fs::path dir = exe.parent_path();
    STARTUPINFOW si{}; si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    bool ok = false;
    if (isElevated()) {
        wchar_t sys[MAX_PATH]{};
        GetWindowsDirectoryW(sys, MAX_PATH);
        const std::wstring explorer = std::wstring(sys) + L"\\explorer.exe";
        std::wstring cmd = L"\"" + explorer + L"\" \"" + exe.wstring() + L"\"";
        ok = CreateProcessW(explorer.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, dir.c_str(), &si, &pi) != 0;
    } else {
        std::wstring cmd = L"\"" + exe.wstring() + L"\"";
        ok = CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, dir.c_str(), &si, &pi) != 0;
    }
    if (ok) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    else logLine("Falha ao iniciar a aplicação (erro " + std::to_string(GetLastError()) + ").");
    return ok;
}

int run()
{
    Args args;
    std::string argError;
    if (!parseArgs(&args, &argError)) return 10;      // sem registo: o caminho do log não é de confiança
    g_log = args.log;
    const fs::path workDir = args.zip.parent_path();
    logLine("=== VYTRIXUpdater " + args.version + " (elevado: " + (isElevated() ? "sim" : "não") + ") ===");

    wchar_t selfBuf[MAX_PATH * 2]{};
    GetModuleFileNameW(nullptr, selfBuf, MAX_PATH * 2);
    const fs::path self = selfBuf;
    const fs::path installDir = self.parent_path();
    const fs::path appExe = installDir / L"VYTRIX.exe";
    if (!fs::exists(appExe)) { logLine("VYTRIX.exe não existe na pasta do atualizador; abortado."); writeResult(workDir, false, false, args.version, "Instalação não reconhecida."); return 11; }

    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Global\\VYTRIXUpdaterSingleInstance");
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) { logLine("Já existe uma atualização em curso."); return 12; }

    auto fail = [&](const std::string &msg, bool rolledBack, int code) {
        logLine("ERRO: " + msg);
        writeResult(workDir, false, rolledBack, args.version, msg);
        return code;
    };

    // 1. Ler e verificar o pacote ANTES de a app fechar.
    std::vector<unsigned char> zipBytes;
    std::string err;
    if (!readWholeFile(args.zip, &zipBytes, &err)) return fail(err, false, 20);
    if (zipBytes.size() != args.size) return fail("O tamanho do pacote não corresponde ao esperado.", false, 21);
    if (Sha256::hex(zipBytes.data(), zipBytes.size()) != args.sha256) return fail("A soma SHA-256 do pacote não corresponde. Instalação bloqueada.", false, 22);
    ZipPackage package;
    if (!package.open(zipBytes.data(), zipBytes.size(), requiredPackageFiles())) return fail(package.error(), false, 23);
    logLine("Pacote verificado: " + std::to_string(package.files().size()) + " ficheiros.");

    touchFlag(workDir, "updater-ready.flag");

    // 2. Esperar que a app termine (nunca a forçamos a fechar).
    if (!waitForProcess(args.pid, 90000)) return fail("A aplicação não fechou a tempo. Nada foi alterado.", false, 30);
    if (fileExistsFlag(workDir, "updater-cancel.flag")) { logLine("Cancelado pela aplicação."); return 31; }
    logLine("Aplicação terminada.");

    InstallTransaction::cleanLeftovers(installDir, logLine);

    // 3. Parar o serviço privilegiado (os seus ficheiros vão ser substituídos).
    bool stopFailed = false;
    const ServiceState svc = stopServiceIfRunning(&stopFailed);
    if (stopFailed) {
        if (svc.installed) startServiceAgain();
        launchApp(appExe);
        return fail(isElevated() ? "Não foi possível parar o serviço VYTRIX." : "É necessária permissão de administrador para atualizar o serviço VYTRIX.", false, 40);
    }

    // 4. Instalar com cópia de segurança.
    InstallTransaction tx(installDir, logLine);
    bool rolledBack = false;
    bool ok = tx.stage(package) && tx.swap() && tx.verify(package);
    if (!ok) {
        const std::string why = tx.error();
        tx.rollback();
        rolledBack = true;
        if (svc.wasRunning) startServiceAgain();
        launchApp(appExe);
        return fail(why.empty() ? "A instalação falhou." : why, rolledBack, 50);
    }

    if (svc.wasRunning) startServiceAgain();

    // 5. Arrancar a nova versão. Se nem isso funcionar, voltar à anterior.
    if (!launchApp(appExe)) {
        tx.rollback();
        if (svc.installed) { bool ignored = false; stopServiceIfRunning(&ignored); startServiceAgain(); }
        launchApp(appExe);
        return fail("A nova versão não arrancou; foi reposta a versão anterior.", true, 60);
    }

    tx.commit();
    InstallTransaction::cleanLeftovers(installDir, logLine);
    writeResult(workDir, true, false, args.version, "");
    std::error_code ec;
    fs::remove(args.zip, ec);
    fs::remove(workDir / "updater-ready.flag", ec);
    logLine("Atualização concluída: " + args.version);
    if (mutex) { ReleaseMutex(mutex); CloseHandle(mutex); }
    return 0;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    try { return run(); }
    catch (const std::exception &e) { logLine(std::string("Exceção: ") + e.what()); return 99; }
    catch (...) { logLine("Exceção desconhecida."); return 99; }
}
