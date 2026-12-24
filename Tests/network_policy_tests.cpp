#include "NetworkPolicy.h"

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {
int failures = 0;
void check(bool condition, std::string_view name)
{
    if (condition) std::cout << "[OK] " << name << '\n';
    else { std::cout << "[FAIL] " << name << '\n'; ++failures; }
}
}

int main()
{
    using namespace vytrix::network;
    check(kDnsPresets.size() == 3, "catálogo DNS com três fornecedores permitidos");
    check(findDnsPreset("cloudflare") != nullptr, "Cloudflare disponível");
    check(findDnsPreset("google") != nullptr, "Google disponível");
    check(findDnsPreset("quad9") != nullptr, "Quad9 disponível");
    check(findDnsPreset("unknown") == nullptr, "fornecedor arbitrário recusado");
    check(findDnsPreset("cloudflare")->dohTemplate == "https://cloudflare-dns.com/dns-query",
          "template DoH Cloudflare fixo");
    check(findDnsPreset("google")->dohTemplate == "https://dns.google/dns-query",
          "template DoH Google fixo");
    check(findDnsPreset("quad9")->dohTemplate == "https://dns.quad9.net/dns-query",
          "template DoH Quad9 fixo");
    check(isManagedTcpSetting("Internet"), "perfil TCP Internet permitido");
    check(isManagedTcpSetting("DatacenterCustom"), "perfil TCP DatacenterCustom permitido");
    check(!isManagedTcpSetting("Anything"), "perfil TCP desconhecido recusado");
    check(!isManagedTcpSetting("SYSTEM"), "instância TCP arbitrária recusada");
    check(isHexGuid("00112233-4455-6677-8899-aabbccddeeff"), "GUID de adaptador válido");
    check(!isHexGuid("00112233-4455-6677-8899-aabbccddeefg"), "GUID com caractere inválido recusado");
    check(!isHexGuid("{00112233-4455-6677-8899-aabbccddeeff}"), "GUID com formato não canónico recusado");
    check(isSafeResolverId("quad9") && !isSafeResolverId("custom"), "IDs de fornecedores com allowlist");
    std::cout << failures << " falhas.\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
