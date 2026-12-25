#include "Memory/MemoryCleanPolicy.h"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

int main()
{
    using namespace vytrix::memory;
    int failures = 0, checks = 0;
    const auto check = [&](bool ok, const char *name) {
        ++checks;
        if (!ok) { ++failures; std::cerr << "FAIL: " << name << '\n'; }
    };

    const std::vector<std::string> none;
    check(canTrimWorkingSet("chrome.exe", "C:\\\\Program Files\\\\Google\\\\Chrome\\\\chrome.exe", false, false, none).allow,
          "browser de utilizador pode ser aparado");
    check(!canTrimWorkingSet("lsass.exe", "C:\\\\Windows\\\\System32\\\\lsass.exe", false, true, none).allow,
          "lsass protegido");
    check(!canTrimWorkingSet("svchost.exe", "C:\\\\Windows\\\\System32\\\\svchost.exe", true, true, none).allow,
          "serviço protegido");
    check(!canTrimWorkingSet("VYTRIX.exe", "C:\\\\VYTRIX\\\\VYTRIX.exe", false, false, none).allow,
          "VYTRIX nunca é aparado");
    check(!canTrimWorkingSet("EasyAntiCheat.exe", "C:\\\\Games\\\\EasyAntiCheat.exe", false, false, none).allow,
          "anti-cheat protegido");
    check(canTrimWorkingSet("FortniteClient-Win64-Shipping.exe",
                            "C:\\Fortnite\\FortniteClient-Win64-Shipping.exe", false, false, none).allow,
          "jogo de utilizador pode ser aparado");
    check(!canTrimWorkingSet("chrome.exe", "C:\\\\Chrome\\\\chrome.exe", false, false, {"chrome.exe"}).allow,
          "lista de permissões bloqueia");
    check(!canTrimWorkingSet("chrome.exe", "C:\\\\Chrome\\\\chrome.exe", false, false,
                             {"C:\\\\Chrome\\\\chrome.exe"}).allow,
          "lista de permissões por caminho");
    check(!canTrimWorkingSet("notepad.exe", "", false, false, none).allow, "sem caminho recusado");
    check(!canTrimWorkingSet("spotify.exe", "C:\\\\Spotify\\\\spotify.exe", true, false, none).allow,
          "host de serviço recusado");
    check(validAutoTrigger("game") && validAutoTrigger("threshold") && !validAutoTrigger("kill"),
          "gatilhos de rotina fechados");
    check(validAutoIntervalMinutes(60) && !validAutoIntervalMinutes(7), "intervalos de rotina fechados");
    check(isAntiCheatProcess("BEService.exe") && isAntiCheatProcess("vgc.exe"), "anti-cheats conhecidos");
    check(!isAntiCheatProcess("FortniteClient-Win64-Shipping.exe"), "Fortnite não é anti-cheat");

    std::cout << checks << " checks, " << failures << " failures\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
