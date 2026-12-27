#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>
#include <QVector>

#ifndef MOD_ALT
#define MOD_ALT 0x0001
#define MOD_CONTROL 0x0002
#define MOD_SHIFT 0x0004
#endif

struct AppEntry {
    QString id;
    QString name;
    QString exePath;
    QString argsTemplate;  // Default: "{url}" or empty (appends quoted url)
    QString privacyArgs;   // e.g. "-private-window", "--incognito", "-inprivate"
    QString iconPath;      // Optional override; defaults to exePath
    int usage = 0;
    bool enabled = true;
};

struct DomainRule {
    QString type = "domain"; // "domain", "contains", "prefix", "regex"
    QString pattern;
    QString appId;
    bool enabled = true;
};

struct AppConfig {
    int themeMode = 0;              // 0 = Auto Chameleon, 1..10 = Glickko Seed
    int popupPosition = 0;          // 0 = Mouse Cursor, 1 = Screen Center
    bool autoCloseOnFocusLost = true;
    bool autoCleanUrls = false;
    bool rulesEnabled = true;
    bool stayInTray = true;
    bool clipboardHotkeyEnabled = true;
    unsigned int clipboardHotkeyMod = MOD_ALT | MOD_SHIFT;
    unsigned int clipboardHotkeyVk = 0x4C; // 'L' -> Alt+Shift+L
    QVector<AppEntry> apps;
    QVector<DomainRule> rules;
};

namespace XyzConfig {

inline QString getPortableDir(const QString& folder) {
    QDir dir(QCoreApplication::applicationDirPath());
    if (dir.exists(folder)) return dir.absoluteFilePath(folder) + "/";
    dir.cdUp();
    if (dir.exists(folder)) return dir.absoluteFilePath(folder) + "/";
    QString fallback = QCoreApplication::applicationDirPath() + "/" + folder + "/";
    QDir().mkpath(fallback);
    return fallback;
}

inline QString getRootLauncherPath() {
    QDir dir(QCoreApplication::applicationDirPath());
    // If running from _internal/XYZ-Web-Pick-Core.exe, root launcher is ../XYZ-Web-Pick.exe
    if (dir.dirName().compare("_internal", Qt::CaseInsensitive) == 0) {
        dir.cdUp();
    }
    QString candidate = QDir::toNativeSeparators(dir.absoluteFilePath("XYZ-Web-Pick.exe"));
    if (QFileInfo::exists(candidate)) return candidate;
    return QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
}

inline QString getRootFolderPath() {
    QFileInfo fi(getRootLauncherPath());
    return QDir::toNativeSeparators(fi.absolutePath());
}

inline QString configFilePath() {
    return getPortableDir("Data") + "config.json";
}

inline QString makeId(const QString& nameHint) {
    QString slug = nameHint.toLower();
    slug.replace(QRegularExpression("[^a-z0-9]+"), "-");
    slug = slug.trimmed();
    while (slug.startsWith('-')) slug.remove(0, 1);
    while (slug.endsWith('-')) slug.chop(1);
    if (slug.isEmpty()) slug = "app";
    return slug + "-" + QUuid::createUuid().toString(QUuid::Id128).left(6);
}

inline QString guessPrivacyArgs(const QString& exeOrName) {
    QString low = exeOrName.toLower();
    if (low.contains("floorp") || low.contains("firefox") || low.contains("librewolf") || low.contains("zen") || low.contains("waterfox")) {
        return "-private-window";
    }
    if (low.contains("msedge") || low.contains("edge")) {
        return "-inprivate";
    }
    if (low.contains("opera")) {
        return "--private";
    }
    if (low.contains("chrome") || low.contains("thorium") || low.contains("brave") || low.contains("vivaldi") || low.contains("chromium") || low.contains("arc")) {
        return "--incognito";
    }
    return QString();
}

// Pure local URL unwrapper & tracker stripper (ZERO network access, executes in microseconds)
inline QString cleanUrlLocal(const QString& rawUrl) {
    QString current = rawUrl.trimmed();
    if (current.isEmpty()) return current;

    QUrl u(current);
    if (!u.isValid() || u.scheme().isEmpty()) return current;

    // 1. Unwrap common redirect wrappers locally
    QString host = u.host().toLower();
    if (host.endsWith("safelinks.protection.outlook.com")) {
        QUrlQuery q(u);
        QString inner = QUrl::fromPercentEncoding(q.queryItemValue("url", QUrl::FullyEncoded).toUtf8());
        if (!inner.isEmpty() && (inner.startsWith("http://") || inner.startsWith("https://"))) {
            u = QUrl(inner);
            host = u.host().toLower();
        }
    } else if ((host == "www.google.com" || host == "google.com") && u.path() == "/url") {
        QUrlQuery q(u);
        QString inner = q.queryItemValue("q", QUrl::FullyDecoded);
        if (inner.isEmpty()) inner = q.queryItemValue("url", QUrl::FullyDecoded);
        if (!inner.isEmpty() && (inner.startsWith("http://") || inner.startsWith("https://"))) {
            u = QUrl(inner);
            host = u.host().toLower();
        }
    }

    // 2. Strip tracking query parameters
    if (u.hasQuery()) {
        static const QSet<QString> exactStrip = {
            "fbclid", "gclid", "dclid", "gbraid", "wbraid", "msclkid",
            "igshid", "mc_cid", "mc_eid", "si", "spm", "ref_src", "ref_url",
            "_hsenc", "_hsmi", "vero_id", "yclid", "wickedid", "oly_anon_id",
            "oly_enc_id", "__twitter_impression", "s", "t"
        };
        QUrlQuery orig(u);
        QUrlQuery cleaned;
        bool changed = false;
        const auto items = orig.queryItems(QUrl::FullyEncoded);
        for (const auto& pair : items) {
            QString k = pair.first.toLower();
            bool isYoutubeTime = (k == "t" && (host.contains("youtube.com") || host == "youtu.be"));
            bool isTracker = k.startsWith("utm_") || (!isYoutubeTime && exactStrip.contains(k));
            if (isTracker) {
                changed = true;
                continue;
            }
            cleaned.addQueryItem(pair.first, pair.second);
        }
        if (changed) {
            u.setQuery(cleaned);
        }
    }

    return u.toString(QUrl::FullyEncoded);
}

// Extract a usable URL from arbitrary clipboard text (or raw link)
inline QString extractUrlFromText(const QString& raw) {
    QString text = raw.trimmed();
    if (text.isEmpty()) return QString();

    // Remove surrounding quotes or angle brackets
    if ((text.startsWith('"') && text.endsWith('"')) ||
        (text.startsWith('<') && text.endsWith('>'))) {
        text = text.mid(1, text.size() - 2).trimmed();
    }

    // Direct http/https/ftp/file/magnet/about URL
    static const QRegularExpression explicitUrlRx(
        R"((https?://[^\s"'<>\]\)]+|file:///[^\s"'<>\]\)]+|ftp://[^\s"'<>\]\)]+))",
        QRegularExpression::CaseInsensitiveOption
    );
    auto m = explicitUrlRx.match(text);
    if (m.hasMatch()) {
        QString found = m.captured(1);
        while (found.endsWith('.') || found.endsWith(',') || found.endsWith(';')) {
            found.chop(1);
        }
        return found;
    }

    // Domain-like bare link without scheme (e.g. "github.com/foo/bar" or "localhost:3000")
    static const QRegularExpression bareDomainRx(
        R"(^((?:www\.)?[a-zA-Z0-9-]+(?:\.[a-zA-Z0-9-]+)+(?::\d+)?(?:/[^\s]*)?|localhost:\d+(?:/[^\s]*)?)$)"
    );
    if (!text.contains('\n') && bareDomainRx.match(text).hasMatch()) {
        return "https://" + text;
    }

    // Local HTML file path
    QFileInfo fi(text);
    if (fi.exists() && fi.isFile()) {
        return QUrl::fromLocalFile(fi.absoluteFilePath()).toString();
    }

    return QString();
}

inline QString extractDisplayHost(const QString& urlStr) {
    QUrl u(urlStr.trimmed());
    if (u.isValid() && !u.host().isEmpty()) {
        return u.host().toLower();
    }
    return QString();
}

inline QString matchRule(const AppConfig& cfg, const QString& urlStr) {
    if (!cfg.rulesEnabled || urlStr.trimmed().isEmpty()) return QString();
    QUrl u(urlStr.trimmed());
    QString host = u.host().toLower();
    QString full = urlStr.trimmed();

    for (const auto& rule : cfg.rules) {
        if (!rule.enabled || rule.pattern.trimmed().isEmpty() || rule.appId.isEmpty()) continue;
        QString pat = rule.pattern.trimmed();
        bool matched = false;
        if (rule.type == "domain") {
            QString p = pat.toLower();
            if (p.startsWith("*.")) p = p.mid(2);
            matched = (host == p) || host.endsWith("." + p);
        } else if (rule.type == "contains") {
            matched = full.contains(pat, Qt::CaseInsensitive);
        } else if (rule.type == "prefix") {
            matched = full.startsWith(pat, Qt::CaseInsensitive);
        } else if (rule.type == "regex") {
            QRegularExpression rx(pat, QRegularExpression::CaseInsensitiveOption);
            matched = rx.isValid() && rx.match(full).hasMatch();
        }
        if (matched) {
            // Confirm app exists and is enabled
            for (const auto& app : cfg.apps) {
                if (app.id == rule.appId && app.enabled) {
                    return app.id;
                }
            }
        }
    }
    return QString();
}

inline bool save(const AppConfig& cfg) {
    QJsonObject root;
    root["version"] = 1;
    root["themeMode"] = cfg.themeMode;
    root["popupPosition"] = cfg.popupPosition;
    root["autoCloseOnFocusLost"] = cfg.autoCloseOnFocusLost;
    root["autoCleanUrls"] = cfg.autoCleanUrls;
    root["rulesEnabled"] = cfg.rulesEnabled;
    root["stayInTray"] = cfg.stayInTray;
    root["clipboardHotkeyEnabled"] = cfg.clipboardHotkeyEnabled;
    root["clipboardHotkeyMod"] = static_cast<int>(cfg.clipboardHotkeyMod);
    root["clipboardHotkeyVk"] = static_cast<int>(cfg.clipboardHotkeyVk);

    QJsonArray appsArr;
    for (const auto& a : cfg.apps) {
        QJsonObject o;
        o["id"] = a.id;
        o["name"] = a.name;
        o["exePath"] = a.exePath;
        o["argsTemplate"] = a.argsTemplate;
        o["privacyArgs"] = a.privacyArgs;
        o["iconPath"] = a.iconPath;
        o["usage"] = a.usage;
        o["enabled"] = a.enabled;
        appsArr.append(o);
    }
    root["apps"] = appsArr;

    QJsonArray rulesArr;
    for (const auto& r : cfg.rules) {
        QJsonObject o;
        o["type"] = r.type;
        o["pattern"] = r.pattern;
        o["appId"] = r.appId;
        o["enabled"] = r.enabled;
        rulesArr.append(o);
    }
    root["rules"] = rulesArr;

    QSaveFile f(configFilePath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return f.commit();
}

inline bool load(AppConfig& cfg) {
    QFile f(configFilePath());
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) return false;
    QJsonParseError err{};
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    f.close();
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return false;

    QJsonObject root = doc.object();
    cfg.themeMode = root.value("themeMode").toInt(0);
    cfg.popupPosition = root.value("popupPosition").toInt(0);
    cfg.autoCloseOnFocusLost = root.value("autoCloseOnFocusLost").toBool(true);
    cfg.autoCleanUrls = root.value("autoCleanUrls").toBool(false);
    cfg.rulesEnabled = root.value("rulesEnabled").toBool(true);
    cfg.stayInTray = root.value("stayInTray").toBool(true);
    cfg.clipboardHotkeyEnabled = root.value("clipboardHotkeyEnabled").toBool(true);
    cfg.clipboardHotkeyMod = static_cast<unsigned int>(root.value("clipboardHotkeyMod").toInt(MOD_ALT | MOD_SHIFT));
    cfg.clipboardHotkeyVk = static_cast<unsigned int>(root.value("clipboardHotkeyVk").toInt(0x4C));

    cfg.apps.clear();
    for (const auto& v : root.value("apps").toArray()) {
        QJsonObject o = v.toObject();
        AppEntry a;
        a.id = o.value("id").toString();
        a.name = o.value("name").toString();
        a.exePath = o.value("exePath").toString();
        a.argsTemplate = o.value("argsTemplate").toString("{url}");
        a.privacyArgs = o.value("privacyArgs").toString();
        a.iconPath = o.value("iconPath").toString();
        a.usage = o.value("usage").toInt(0);
        a.enabled = o.value("enabled").toBool(true);
        if (a.id.isEmpty()) a.id = makeId(a.name);
        if (!a.name.isEmpty() && !a.exePath.isEmpty()) {
            cfg.apps.append(a);
        }
    }

    cfg.rules.clear();
    for (const auto& v : root.value("rules").toArray()) {
        QJsonObject o = v.toObject();
        DomainRule r;
        r.type = o.value("type").toString("domain");
        r.pattern = o.value("pattern").toString();
        r.appId = o.value("appId").toString();
        r.enabled = o.value("enabled").toBool(true);
        if (!r.pattern.isEmpty() && !r.appId.isEmpty()) {
            cfg.rules.append(r);
        }
    }
    return true;
}

inline QString formatHotkeyLabel(unsigned int mod, unsigned int vk) {
    QStringList parts;
    if (mod & MOD_CONTROL) parts << "Ctrl";
    if (mod & MOD_ALT) parts << "Alt";
    if (mod & MOD_SHIFT) parts << "Shift";
    if (vk >= 'A' && vk <= 'Z') {
        parts << QString(QChar(static_cast<ushort>(vk)));
    } else if (vk >= '0' && vk <= '9') {
        parts << QString(QChar(static_cast<ushort>(vk)));
    } else if (vk >= 0x70 && vk <= 0x7B) {
        parts << QString("F%1").arg(vk - 0x70 + 1);
    } else {
        parts << QString("0x%1").arg(vk, 2, 16, QChar('0')).toUpper();
    }
    return parts.join("+");
}

} // namespace XyzConfig
