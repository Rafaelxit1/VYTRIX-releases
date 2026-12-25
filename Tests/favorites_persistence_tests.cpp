#include "AppSettings.h"

#include <QCoreApplication>
#include <QSettings>
#include <cstdlib>
#include <iostream>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("VYTRIX"));
    QCoreApplication::setApplicationName(QStringLiteral("VYTRIX"));

    int checks = 0, failures = 0;
    const auto check = [&](bool ok, const char *name) {
        ++checks;
        if (!ok) { ++failures; std::cerr << "FAIL: " << name << '\n'; }
    };

    {
        QSettings wipe(QStringLiteral("VYTRIX"), QStringLiteral("VYTRIX"));
        wipe.remove(QStringLiteral("games/favorites"));
        wipe.remove(QStringLiteral("appearance/ambientBackground"));
        wipe.sync();
    }

    AppSettings settings;
    check(settings.ambientBackground(), "fundo ambiente começa ligado");
    settings.setAmbientBackground(false);
    check(!settings.ambientBackground(), "fundo ambiente pode ser desligado");
    AppSettings ambientReloaded;
    check(!ambientReloaded.ambientBackground(), "fundo ambiente persiste desligado");
    ambientReloaded.setAmbientBackground(true);
    check(!settings.isFavoriteGame(QStringLiteral("steam:730")), "favorito inexistente começa desligado");
    settings.toggleFavoriteGame(QStringLiteral("steam:730"));
    check(settings.isFavoriteGame(QStringLiteral("steam:730")), "favorito fica marcado");
    check(settings.favoriteGameIds().contains(QStringLiteral("steam:730")), "lista de favoritos contém o id");

    AppSettings reloaded;
    check(reloaded.isFavoriteGame(QStringLiteral("steam:730")), "favorito persiste em AppSettings/QSettings");
    reloaded.toggleFavoriteGame(QStringLiteral("steam:730"));
    check(!reloaded.isFavoriteGame(QStringLiteral("steam:730")), "favorito pode ser removido");

    AppSettings again;
    check(!again.isFavoriteGame(QStringLiteral("steam:730")), "remoção também persiste");

    std::cout << checks << " checks, " << failures << " failures\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
