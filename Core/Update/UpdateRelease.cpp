#include "UpdateRelease.h"

#include <QJsonDocument>
#include <QRegularExpression>

namespace vytrix::update {

const ReleaseAsset *ReleaseInfo::findAsset(const QString &name) const
{
    for (const auto &a : assets)
        if (a.name == name) return &a;
    return nullptr;
}

bool isTrustedAssetUrl(const QUrl &url, const QString &expectedTag, QString *why)
{
    auto fail = [&](const char *r) { if (why) *why = QString::fromUtf8(r); return false; };
#ifdef VYTRIX_UPDATE_TESTING
    // Só em compilações de teste: permite um servidor HTTP local (VYTRIX_UPDATE_TEST_HOST="127.0.0.1:PORTA").
    const QString testHost = qEnvironmentVariable("VYTRIX_UPDATE_TEST_HOST");
    const bool testUrl = !testHost.isEmpty() && url.scheme() == QLatin1String("http") && url.authority() == testHost;
#else
    const bool testUrl = false;
#endif
    if (!testUrl) {
        if (!url.isValid() || url.scheme() != QLatin1String("https")) return fail("O endereço não é HTTPS.");
        if (url.host().compare(QStringLiteral("github.com"), Qt::CaseInsensitive) != 0) return fail("O endereço não pertence ao GitHub.");
        if (!url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment() || url.port() != -1) return fail("Endereço com partes inesperadas.");
    }
    const QString prefix = QStringLiteral("/%1/%2/releases/download/%3/")
                               .arg(QString::fromLatin1(kRepoOwner), QString::fromLatin1(kRepoName), expectedTag);
    if (!url.path(QUrl::FullyDecoded).startsWith(prefix, Qt::CaseInsensitive)) return fail("O endereço não pertence ao repositório oficial do VYTRIX.");
    const QString file = url.path(QUrl::FullyDecoded).mid(prefix.size());
    if (file.isEmpty() || file.contains(QLatin1Char('/')) || file.contains(QLatin1String(".."))) return fail("Nome de ficheiro inválido no endereço.");
    return true;
}

bool parseRelease(const QJsonObject &o, ReleaseInfo *out, QString *error)
{
    auto fail = [&](const QString &m) { if (error) *error = m; return false; };
    ReleaseInfo r;
    r.tag = o.value(QStringLiteral("tag_name")).toString();
    if (r.tag.isEmpty() || r.tag.size() > 64) return fail(QStringLiteral("Release sem tag válida."));
    r.versionText = r.tag.startsWith(QLatin1Char('v')) || r.tag.startsWith(QLatin1Char('V')) ? r.tag.mid(1) : r.tag;
    if (!parseSemVer(r.versionText.toStdString(), &r.version)) return fail(QStringLiteral("A tag \"%1\" não é uma versão semântica.").arg(r.tag));
    r.prerelease = o.value(QStringLiteral("prerelease")).toBool(false) || r.version.isPrerelease();
    r.draft = o.value(QStringLiteral("draft")).toBool(false);
    r.notes = o.value(QStringLiteral("body")).toString().left(8000);
    const QJsonArray assets = o.value(QStringLiteral("assets")).toArray();
    for (const auto &v : assets) {
        const QJsonObject a = v.toObject();
        ReleaseAsset asset;
        asset.name = a.value(QStringLiteral("name")).toString();
        asset.url = QUrl(a.value(QStringLiteral("browser_download_url")).toString());
        asset.size = static_cast<qint64>(a.value(QStringLiteral("size")).toDouble(-1));
        if (a.contains(QStringLiteral("state")) && a.value(QStringLiteral("state")).toString() != QLatin1String("uploaded")) continue;
        if (!asset.name.isEmpty()) r.assets.append(asset);
    }
    if (out) *out = r;
    return true;
}

bool pickLatestRelease(const QJsonArray &releases, bool includePrerelease, ReleaseInfo *out)
{
    bool found = false;
    ReleaseInfo best;
    for (const auto &v : releases) {
        ReleaseInfo r;
        if (!parseRelease(v.toObject(), &r, nullptr)) continue;
        if (r.draft) continue;
        if (r.prerelease && !includePrerelease) continue;
        if (!found || compareSemVer(r.version, best.version) > 0) { best = r; found = true; }
    }
    if (found && out) *out = best;
    return found;
}

bool parseManifest(const QByteArray &json, ReleaseManifest *out, QString *error)
{
    auto fail = [&](const QString &m) { if (error) *error = m; return false; };
    if (json.isEmpty() || json.size() > 256 * 1024) return fail(QStringLiteral("Manifesto vazio ou demasiado grande."));
    QJsonParseError pe{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) return fail(QStringLiteral("Manifesto inválido."));
    const QJsonObject o = doc.object();
    ReleaseManifest m;
    m.version = o.value(QStringLiteral("version")).toString();
    m.tag = o.value(QStringLiteral("tag")).toString();
    m.platform = o.value(QStringLiteral("platform")).toString();
    m.package = o.value(QStringLiteral("package")).toString();
    m.sha256 = o.value(QStringLiteral("sha256")).toString().toLower();
    m.notes = o.value(QStringLiteral("releaseNotes")).toString().left(8000);
    const QJsonValue size = o.value(QStringLiteral("size"));
    if (!size.isDouble() || size.toDouble() <= 0 || size.toDouble() > 1024.0 * 1024 * 1024) return fail(QStringLiteral("Tamanho inválido no manifesto."));
    m.size = static_cast<qint64>(size.toDouble());
    if (m.version.isEmpty() || m.tag.isEmpty() || m.platform.isEmpty() || m.package.isEmpty()) return fail(QStringLiteral("Manifesto incompleto."));
    static const QRegularExpression hex(QStringLiteral("^[0-9a-f]{64}$"));
    if (!hex.match(m.sha256).hasMatch()) return fail(QStringLiteral("SHA-256 inválido no manifesto."));
    if (out) *out = m;
    return true;
}

bool validateManifest(const ReleaseManifest &m, const ReleaseInfo &r, const ReleaseAsset **packageAsset, QString *error)
{
    auto fail = [&](const QString &msg) { if (error) *error = msg; return false; };
    SemVer mv;
    if (!parseSemVer(m.version.toStdString(), &mv) || compareSemVer(mv, r.version) != 0) return fail(QStringLiteral("A versão do manifesto não corresponde à release."));
    if (m.tag != r.tag) return fail(QStringLiteral("A tag do manifesto não corresponde à release."));
    if (m.platform != QLatin1String(kPlatform)) return fail(QStringLiteral("O pacote não é para Windows x64."));
    if (m.package != QLatin1String(kPackageAsset)) return fail(QStringLiteral("Nome de pacote inesperado no manifesto."));
    const ReleaseAsset *pkg = r.findAsset(m.package);
    if (!pkg) return fail(QStringLiteral("O pacote de atualização não está anexado à release."));
    if (pkg->size > 0 && pkg->size != m.size) return fail(QStringLiteral("O tamanho do pacote não corresponde ao manifesto."));
    QString why;
    if (!isTrustedAssetUrl(pkg->url, r.tag, &why)) return fail(why);
    if (packageAsset) *packageAsset = pkg;
    return true;
}

} // namespace vytrix::update
