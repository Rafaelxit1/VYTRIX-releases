// Transporte UDP para o benchmark DNS (Winsock no Windows, sockets BSD no resto).
#include "DnsBenchmark.h"

#include <chrono>
#include <cstring>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
using sock_t = SOCKET;
static void closeSock(sock_t s) { closesocket(s); }
static bool ensureNet() { static bool ok = [] { WSADATA d; return WSAStartup(MAKEWORD(2, 2), &d) == 0; }(); return ok; }
static int pollOne(sock_t s, int ms) { WSAPOLLFD p{}; p.fd = s; p.events = POLLRDNORM; return WSAPoll(&p, 1, ms); }
static const sock_t kBad = INVALID_SOCKET;
#else
#  include <arpa/inet.h>
#  include <netdb.h>
#  include <poll.h>
#  include <sys/socket.h>
#  include <unistd.h>
using sock_t = int;
static void closeSock(sock_t s) { ::close(s); }
static bool ensureNet() { return true; }
static int pollOne(sock_t s, int ms) { pollfd p{}; p.fd = s; p.events = POLLIN; return ::poll(&p, 1, ms); }
static const sock_t kBad = -1;
#endif

namespace vx::net {

bool UdpDnsTransport::exchange(const std::string &server, uint16_t port, const std::vector<uint8_t> &query,
                               int timeoutMs, std::vector<uint8_t> &response, double &elapsedMs, std::string &err)
{
    if (!ensureNet()) { err = "Winsock indisponível"; return false; }
    addrinfo hints{}, *ai = nullptr;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_flags = AI_NUMERICHOST | AI_NUMERICSERV;   // só IPs literais: nunca resolve nomes
    const std::string portStr = std::to_string(port);
    if (getaddrinfo(server.c_str(), portStr.c_str(), &hints, &ai) != 0 || !ai) { err = "endereço inválido"; return false; }

    sock_t s = ::socket(ai->ai_family, SOCK_DGRAM, IPPROTO_UDP);
    if (s == kBad) { freeaddrinfo(ai); err = "não foi possível criar o socket"; return false; }
    if (!m_source.empty()) {          // associa ao IP do adaptador escolhido
        addrinfo sh{}, *sa = nullptr;
        sh.ai_family = ai->ai_family; sh.ai_socktype = SOCK_DGRAM; sh.ai_flags = AI_NUMERICHOST | AI_NUMERICSERV;
        if (getaddrinfo(m_source.c_str(), "0", &sh, &sa) != 0 || !sa) { closeSock(s); freeaddrinfo(ai); err = "endereço de origem inválido"; return false; }
        const int br = ::bind(s, sa->ai_addr, static_cast<int>(sa->ai_addrlen));
        freeaddrinfo(sa);
        if (br != 0) { closeSock(s); freeaddrinfo(ai); err = "não foi possível usar o adaptador escolhido"; return false; }
    }
    // connect() num socket UDP faz o sistema descartar respostas de outras origens.
    if (::connect(s, ai->ai_addr, static_cast<int>(ai->ai_addrlen)) != 0) {
        closeSock(s); freeaddrinfo(ai); err = "sem rota para o resolver"; return false;
    }
    freeaddrinfo(ai);

    const auto t0 = std::chrono::steady_clock::now();
    if (::send(s, reinterpret_cast<const char *>(query.data()), static_cast<int>(query.size()), 0) < 0) {
        closeSock(s); err = "falha ao enviar"; return false;
    }
    const int pr = pollOne(s, timeoutMs);
    if (pr <= 0) { closeSock(s); err = pr == 0 ? "timeout" : "erro no socket"; return false; }
    std::vector<uint8_t> buf(1500);
    const int n = ::recv(s, reinterpret_cast<char *>(buf.data()), static_cast<int>(buf.size()), 0);
    const auto t1 = std::chrono::steady_clock::now();
    closeSock(s);
    if (n <= 0) { err = "erro ao receber"; return false; }
    buf.resize(static_cast<size_t>(n));
    response = std::move(buf);
    elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return true;
}

} // namespace vx::net
