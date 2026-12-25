#pragma once
// Interpretação das GitHub Releases e do release-manifest.json (sem rede: só dados).
#include "SemVer.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QUrl>

namespace vytrix::update {

inline constexpr char kRepoOwner[] = "Rafaelxit1";
inline constexpr char kRepoName[] = "VYTRIX-releases";
inline constexpr char kPackageAsset[] = "VYTRIX-win-x64.zip";
inline constexpr char kManifestAsset[] = "release-manifest.json";
inline constexpr char kPlatform[] = "windows-x64";

struct ReleaseAsset
{
    QString name;
    QUrl url;
    qint64 size = 0;
};

struct ReleaseInfo
{
    QString tag;
    QString versionText;   // sem o "v"
    SemVer version;
    bool prerelease = false;
    bool draft = false;
    QString notes;
    QList<ReleaseAsset> assets;

    const ReleaseAsset *findAsset(const QString &name) const;
};

struct ReleaseManifest
{
    QString version, tag, platform, package, sha256, notes;
    qint64 size = 0;
};

// Só aceita URLs https://github.com/<dono>/<repo>/releases/download/<tag>/<ficheiro>
bool isTrustedAssetUrl(const QUrl &url, const QString &expectedTag, QString *why = nullptr);

bool parseRelease(const QJsonObject &object, ReleaseInfo *out, QString *error);

// Escolhe a release mais recente aplicável. 'releases' pode ter 1 elemento (endpoint /latest).
// Ignora rascunhos e (se !includePrerelease) pré-lançamentos. Devolve false se não houver nenhuma.
bool pickLatestRelease(const QJsonArray &releases, bool includePrerelease, ReleaseInfo *out);

bool parseManifest(const QByteArray &json, ReleaseManifest *out, QString *error);

// Cruza o manifesto com a release (tag, versão, plataforma, nome e tamanho do pacote).
bool validateManifest(const ReleaseManifest &manifest, const ReleaseInfo &release,
                      const ReleaseAsset **packageAsset, QString *error);

} // namespace vytrix::update
