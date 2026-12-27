#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <QDir>
#include <QFile>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QVector>

#include "config.hpp"

namespace XyzWin {

// 1. Retry-safe Win32 Unicode Clipboard
inline QString getSysClipboardText() {
    QString result;
    for (int i = 0; i < 20; ++i) {
        if (OpenClipboard(nullptr)) {
            HANDLE hData = GetClipboardData(CF_UNICODETEXT);
            if (hData) {
                auto* pText = static_cast<const wchar_t*>(GlobalLock(hData));
                if (pText) {
                    result = QString::fromWCharArray(pText);
                    GlobalUnlock(hData);
                }
            }
            CloseClipboard();
            break;
        }
        Sleep(20);
    }
    return result;
}

inline bool setSysClipboardText(const QString& text) {
    std::wstring w = text.toStdWString();
    for (int i = 0; i < 20; ++i) {
        if (OpenClipboard(nullptr)) {
            EmptyClipboard();
            HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
            if (hMem) {
                auto* pMem = static_cast<wchar_t*>(GlobalLock(hMem));
                if (pMem) {
                    memcpy(pMem, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
                    GlobalUnlock(hMem);
                    SetClipboardData(CF_UNICODETEXT, hMem);
                }
            }
            CloseClipboard();
            return true;
        }
        Sleep(20);
    }
    return false;
}

// 2. Native Windows Icon Extractor (no caching issues, crisp shell icons)
inline QIcon extractAppIcon(const AppEntry& app) {
    static QFileIconProvider provider;
    QString target = !app.iconPath.trimmed().isEmpty() ? app.iconPath.trimmed() : app.exePath.trimmed();
    if (target.startsWith('"') && target.endsWith('"')) {
        target = target.mid(1, target.size() - 2);
    }
    // Strip trailing ,0 icon index if present
    int comma = target.lastIndexOf(',');
    if (comma > 2 && target.mid(comma + 1).trimmed().toInt() >= 0) {
        QString stripped = target.left(comma);
        if (QFileInfo::exists(stripped)) target = stripped;
    }
    if (QFileInfo::exists(target)) {
        if (target.endsWith(".ico", Qt::CaseInsensitive) ||
            target.endsWith(".png", Qt::CaseInsensitive) ||
            target.endsWith(".svg", Qt::CaseInsensitive)) {
            QIcon direct(target);
            if (!direct.isNull()) return direct;
        }
        QIcon shellIcon = provider.icon(QFileInfo(target));
        if (!shellIcon.isNull()) return shellIcon;
    }
    return QIcon();
}

// 3. Detached Zero-Freeze App Launcher (supports .exe, .bat, .cmd, .lnk + custom args + privacy args)
inline bool launchAppWithUrl(const AppEntry& app, const QString& url, bool privateMode, QString* errorOut = nullptr) {
    QString exe = app.exePath.trimmed();
    if (exe.startsWith('"') && exe.endsWith('"')) {
        exe = exe.mid(1, exe.size() - 2);
    }
    if (exe.isEmpty()) {
        if (errorOut) *errorOut = "Executable path is empty.";
        return false;
    }

    QFileInfo fi(exe);
    if (!fi.exists()) {
        if (errorOut) *errorOut = QString("Executable not found: %1").arg(exe);
        return false;
    }

    QString args;
    if (privateMode && !app.privacyArgs.trimmed().isEmpty()) {
        args = app.privacyArgs.trimmed();
    }

    QString tmpl = app.argsTemplate.trimmed();
    QString quotedUrl = url.trimmed().isEmpty() ? QString() : QString("\"%1\"").arg(url.trimmed());

    if (!tmpl.isEmpty()) {
        QString expanded = tmpl;
        if (expanded.contains("{url}", Qt::CaseInsensitive)) {
            expanded.replace("{url}", quotedUrl, Qt::CaseInsensitive);
        } else if (!quotedUrl.isEmpty()) {
            expanded += " " + quotedUrl;
        }
        if (!args.isEmpty()) args += " ";
        args += expanded;
    } else if (!quotedUrl.isEmpty()) {
        if (!args.isEmpty()) args += " ";
        args += quotedUrl;
    }

    std::wstring wExe = QDir::toNativeSeparators(fi.absoluteFilePath()).toStdWString();
    std::wstring wArgs = args.toStdWString();
    std::wstring wDir = QDir::toNativeSeparators(fi.absolutePath()).toStdWString();

    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    sei.lpVerb = L"open";
    sei.lpFile = wExe.c_str();
    sei.lpParameters = wArgs.empty() ? nullptr : wArgs.c_str();
    sei.lpDirectory = wDir.c_str();
    sei.nShow = SW_SHOWNORMAL;

    if (!ShellExecuteExW(&sei)) {
        DWORD err = GetLastError();
        if (errorOut) *errorOut = QString("ShellExecuteExW failed (code %1)").arg(err);
        return false;
    }
    return true;
}

// 4. Clean executable path extracted from StartMenuInternet shell\open\command
inline QString cleanRegistryCommandPath(const QString& rawCmd) {
    QString s = rawCmd.trimmed();
    if (s.isEmpty()) return QString();
    if (s.startsWith('"')) {
        int endQuote = s.indexOf('"', 1);
        if (endQuote > 1) return s.mid(1, endQuote - 1);
    }
    int exeIdx = s.indexOf(".exe", 0, Qt::CaseInsensitive);
    if (exeIdx > 0) return s.left(exeIdx + 4);
    return s;
}

// 5. Scan Installed Browsers from Registry + Migrate Old BrowserPicker Settings if Present
inline QVector<AppEntry> scanInstalledBrowsers(const QVector<AppEntry>& existing = {}) {
    QVector<AppEntry> found;
    QSet<QString> seenPaths;
    for (const auto& e : existing) {
        seenPaths.insert(QDir::cleanPath(e.exePath).toLower());
    }

    auto tryAdd = [&](const QString& name, const QString& rawPath, int usage = 0, const QString& privOverride = QString()) {
        QString path = cleanRegistryCommandPath(rawPath);
        if (path.isEmpty()) return;
        QString low = path.toLower();
        if (low.contains("browserpicker") || low.contains("xyz-web-pick") || low.contains("iexplore.exe")) return;
        if (!QFileInfo::exists(path)) return;
        QString key = QDir::cleanPath(path).toLower();
        if (seenPaths.contains(key)) return;
        seenPaths.insert(key);

        AppEntry a;
        a.id = XyzConfig::makeId(name);
        a.name = name;
        a.exePath = QDir::toNativeSeparators(path);
        a.argsTemplate = "{url}";
        a.privacyArgs = privOverride.trimmed().isEmpty() ? XyzConfig::guessPrivacyArgs(name + " " + path) : privOverride.trimmed();
        a.usage = usage;
        a.enabled = true;
        found.append(a);
    };

    // Scan HKLM & HKCU StartMenuInternet
    const QStringList roots = {
        "HKEY_LOCAL_MACHINE\\SOFTWARE\\Clients\\StartMenuInternet",
        "HKEY_CURRENT_USER\\SOFTWARE\\Clients\\StartMenuInternet"
    };
    for (const QString& root : roots) {
        QSettings reg(root, QSettings::NativeFormat);
        for (const QString& group : reg.childGroups()) {
            if (group.contains("BrowserPicker", Qt::CaseInsensitive) ||
                group.contains("XYZWebPick", Qt::CaseInsensitive) ||
                group.compare("IEXPLORE.EXE", Qt::CaseInsensitive) == 0) {
                continue;
            }
            reg.beginGroup(group);
            QString displayName = reg.value(".").toString().trimmed();
            if (displayName.isEmpty()) displayName = group;
            QString cmd = reg.value("shell/open/command/.").toString();
            reg.endGroup();
            tryAdd(displayName, cmd);
        }
    }

    return found;
}

inline void importLegacyBrowserPicker(AppConfig& cfg) {
    QString legacyPath = QDir::homePath() + "/AppData/Local/BrowserPicker/settings.json";
    QFile f(legacyPath);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) return;

    QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    if (!doc.isObject()) return;

    QJsonObject root = doc.object();
    QMap<QString, QString> oldNameToNewId;
    QSet<QString> seenPaths;

    for (const auto& v : root.value("BrowserList").toArray()) {
        QJsonObject o = v.toObject();
        if (o.value("Removed").toBool(false)) continue;
        QString name = o.value("Name").toString().trimmed();
        QString cmd = cleanRegistryCommandPath(o.value("Command").toString());
        if (cmd.toLower().contains("iexplore.exe") || cmd.toLower().contains("browserpicker")) continue;

        // Auto-repair stale portable Thorium path if Thorium_AVX2_158 exists
        if (!QFileInfo::exists(cmd) && name.compare("Thorium", Qt::CaseInsensitive) == 0) {
            QString fallback = "D:\\Extras\\Portable\\Thorium_AVX2_158\\Thorium.exe";
            if (QFileInfo::exists(fallback)) cmd = fallback;
        }
        if (!QFileInfo::exists(cmd)) continue;

        QString key = QDir::cleanPath(cmd).toLower();
        if (seenPaths.contains(key)) continue;
        seenPaths.insert(key);

        AppEntry a;
        a.id = XyzConfig::makeId(name);
        a.name = name;
        a.exePath = QDir::toNativeSeparators(cmd);
        a.argsTemplate = "{url}";
        QString priv = o.value("PrivacyArgs").toString().trimmed();
        a.privacyArgs = priv.isEmpty() ? XyzConfig::guessPrivacyArgs(name + " " + cmd) : priv;
        a.usage = o.value("Usage").toInt(0);
        a.enabled = !o.value("Disabled").toBool(false);
        cfg.apps.append(a);
        oldNameToNewId.insert(name, a.id);
    }

    // Sort by usage descending so the most-used browsers sit at keys 1, 2, 3...
    std::stable_sort(cfg.apps.begin(), cfg.apps.end(), [](const AppEntry& a, const AppEntry& b) {
        return a.usage > b.usage;
    });

    // Import deduplicated domain rules
    QSet<QString> seenRules;
    for (const auto& v : root.value("Defaults").toArray()) {
        QJsonObject o = v.toObject();
        QString pat = o.value("Pattern").toString().trimmed();
        QString oldBrowser = o.value("Browser").toString().trimmed();
        if (pat.isEmpty() || !oldNameToNewId.contains(oldBrowser)) continue;
        QString rKey = pat.toLower() + "|" + oldNameToNewId.value(oldBrowser);
        if (seenRules.contains(rKey)) continue;
        seenRules.insert(rKey);

        DomainRule r;
        r.type = "domain";
        r.pattern = pat;
        r.appId = oldNameToNewId.value(oldBrowser);
        r.enabled = true;
        cfg.rules.append(r);
    }
}

// 6. Registry Helpers for Official Windows Browser Registration (HKLM with HKCU fallback)
inline bool writeRegString(HKEY root, const wchar_t* subkey, const wchar_t* valueName, const std::wstring& data) {
    HKEY hKey = nullptr;
    LONG rc = RegCreateKeyExW(root, subkey, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &hKey, nullptr);
    if (rc != ERROR_SUCCESS) return false;
    rc = RegSetValueExW(hKey, valueName, 0, REG_SZ,
                        reinterpret_cast<const BYTE*>(data.c_str()),
                        static_cast<DWORD>((data.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(hKey);
    return rc == ERROR_SUCCESS;
}

inline bool registerAsWindowsBrowser(const QString& launcherExe, QString* scopeOut = nullptr) {
    std::wstring exe = QDir::toNativeSeparators(launcherExe).toStdWString();
    std::wstring cmd = L"\"" + exe + L"\" \"%1\"";
    std::wstring icon = exe + L",0";

    auto tryRoot = [&](HKEY root) -> bool {
        bool ok = true;
        ok &= writeRegString(root, L"SOFTWARE\\Classes\\XYZWebPickURL", nullptr, L"URL:XYZ Web Pick Protocol");
        ok &= writeRegString(root, L"SOFTWARE\\Classes\\XYZWebPickURL", L"URL Protocol", L"");
        ok &= writeRegString(root, L"SOFTWARE\\Classes\\XYZWebPickURL\\DefaultIcon", nullptr, icon);
        ok &= writeRegString(root, L"SOFTWARE\\Classes\\XYZWebPickURL\\shell\\open\\command", nullptr, cmd);

        ok &= writeRegString(root, L"SOFTWARE\\Clients\\StartMenuInternet\\XYZWebPick", nullptr, L"XYZ Web Pick");
        ok &= writeRegString(root, L"SOFTWARE\\Clients\\StartMenuInternet\\XYZWebPick\\DefaultIcon", nullptr, icon);
        ok &= writeRegString(root, L"SOFTWARE\\Clients\\StartMenuInternet\\XYZWebPick\\shell\\open\\command", nullptr, L"\"" + exe + L"\"");

        ok &= writeRegString(root, L"SOFTWARE\\Clients\\StartMenuInternet\\XYZWebPick\\Capabilities", L"ApplicationName", L"XYZ Web Pick");
        ok &= writeRegString(root, L"SOFTWARE\\Clients\\StartMenuInternet\\XYZWebPick\\Capabilities", L"ApplicationDescription", L"Instant zero-freeze URL router and app picker.");
        ok &= writeRegString(root, L"SOFTWARE\\Clients\\StartMenuInternet\\XYZWebPick\\Capabilities", L"ApplicationIcon", icon);
        ok &= writeRegString(root, L"SOFTWARE\\Clients\\StartMenuInternet\\XYZWebPick\\Capabilities\\URLAssociations", L"http", L"XYZWebPickURL");
        ok &= writeRegString(root, L"SOFTWARE\\Clients\\StartMenuInternet\\XYZWebPick\\Capabilities\\URLAssociations", L"https", L"XYZWebPickURL");
        ok &= writeRegString(root, L"SOFTWARE\\Clients\\StartMenuInternet\\XYZWebPick\\Capabilities\\URLAssociations", L"ftp", L"XYZWebPickURL");
        ok &= writeRegString(root, L"SOFTWARE\\Clients\\StartMenuInternet\\XYZWebPick\\Capabilities\\FileAssociations", L".htm", L"XYZWebPickURL");
        ok &= writeRegString(root, L"SOFTWARE\\Clients\\StartMenuInternet\\XYZWebPick\\Capabilities\\FileAssociations", L".html", L"XYZWebPickURL");
        ok &= writeRegString(root, L"SOFTWARE\\Clients\\StartMenuInternet\\XYZWebPick\\Capabilities\\FileAssociations", L".xhtml", L"XYZWebPickURL");

        ok &= writeRegString(root, L"SOFTWARE\\RegisteredApplications", L"XYZWebPick", L"SOFTWARE\\Clients\\StartMenuInternet\\XYZWebPick\\Capabilities");
        return ok;
    };

    if (tryRoot(HKEY_LOCAL_MACHINE)) {
        if (scopeOut) *scopeOut = "HKLM";
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
        return true;
    }
    if (tryRoot(HKEY_CURRENT_USER)) {
        if (scopeOut) *scopeOut = "HKCU";
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
        return true;
    }
    return false;
}

inline bool isRegisteredAsWindowsBrowser() {
    auto checkRoot = [](HKEY root) -> bool {
        HKEY hKey = nullptr;
        LONG rc = RegOpenKeyExW(root, L"SOFTWARE\\Clients\\StartMenuInternet\\XYZWebPick\\Capabilities", 0, KEY_READ, &hKey);
        if (rc == ERROR_SUCCESS) {
            RegCloseKey(hKey);
            return true;
        }
        return false;
    };
    return checkRoot(HKEY_LOCAL_MACHINE) || checkRoot(HKEY_CURRENT_USER);
}

inline bool isDefaultHttpHandler() {
    QSettings reg("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\Shell\\Associations\\UrlAssociations\\https\\UserChoice", QSettings::NativeFormat);
    QString progId = reg.value("ProgId").toString();
    return progId.compare("XYZWebPickURL", Qt::CaseInsensitive) == 0;
}

inline void openWindowsDefaultApps() {
    HKEY hKey = nullptr;
    bool isHklm = (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Clients\\StartMenuInternet\\XYZWebPick", 0, KEY_READ, &hKey) == ERROR_SUCCESS);
    if (hKey) RegCloseKey(hKey);
    const wchar_t* uri = isHklm
        ? L"ms-settings:defaultapps?registeredAppMachine=XYZWebPick"
        : L"ms-settings:defaultapps?registeredAppUser=XYZWebPick";
    ShellExecuteW(nullptr, L"open", uri, nullptr, nullptr, SW_SHOWNORMAL);
}

// 7. User PATH Injection & Removal
inline QString readUserPathRaw() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Environment", 0, KEY_READ, &hKey) != ERROR_SUCCESS) return QString();
    DWORD type = 0, size = 0;
    if (RegQueryValueExW(hKey, L"Path", nullptr, &type, nullptr, &size) != ERROR_SUCCESS || size == 0) {
        RegCloseKey(hKey);
        return QString();
    }
    std::wstring buf(size / sizeof(wchar_t) + 1, L'\0');
    RegQueryValueExW(hKey, L"Path", nullptr, &type, reinterpret_cast<BYTE*>(buf.data()), &size);
    RegCloseKey(hKey);
    return QString::fromWCharArray(buf.c_str());
}

inline bool isDirInUserPath(const QString& dir) {
    QString normTarget = QDir::cleanPath(dir).toLower();
    while (normTarget.endsWith('/')) normTarget.chop(1);
    const QStringList parts = readUserPathRaw().split(';', Qt::SkipEmptyParts);
    for (QString p : parts) {
        p = QDir::cleanPath(p.trimmed()).toLower();
        while (p.endsWith('/')) p.chop(1);
        if (p == normTarget) return true;
    }
    return false;
}

inline bool setDirInUserPath(const QString& dir, bool add) {
    QString normTarget = QDir::cleanPath(dir).toLower();
    while (normTarget.endsWith('/')) normTarget.chop(1);

    QStringList parts = readUserPathRaw().split(';', Qt::SkipEmptyParts);
    QStringList updated;
    bool found = false;
    for (const QString& raw : parts) {
        QString p = QDir::cleanPath(raw.trimmed()).toLower();
        while (p.endsWith('/')) p.chop(1);
        if (p == normTarget) {
            found = true;
            if (add) updated << QDir::toNativeSeparators(dir);
        } else {
            updated << raw.trimmed();
        }
    }
    if (add && !found) {
        updated << QDir::toNativeSeparators(dir);
    }

    std::wstring joined = updated.join(';').toStdWString();
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Environment", 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) return false;
    LONG rc = RegSetValueExW(hKey, L"Path", 0, REG_EXPAND_SZ,
                             reinterpret_cast<const BYTE*>(joined.c_str()),
                             static_cast<DWORD>((joined.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(hKey);
    if (rc == ERROR_SUCCESS) {
        DWORD_PTR res = 0;
        SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"Environment"), SMTO_ABORTIFHUNG, 1500, &res);
        return true;
    }
    return false;
}

// 8. Windows Startup (--tray)
inline bool isAutostartEnabled() {
    QSettings run("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run", QSettings::NativeFormat);
    return run.contains("XYZWebPick");
}

inline void setAutostartEnabled(const QString& launcherExe, bool enabled) {
    QSettings run("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run", QSettings::NativeFormat);
    if (enabled) {
        run.setValue("XYZWebPick", QString("\"%1\" --tray").arg(QDir::toNativeSeparators(launcherExe)));
    } else {
        run.remove("XYZWebPick");
    }
}

} // namespace XyzWin
