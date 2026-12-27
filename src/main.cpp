#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shobjidl.h>

#include <QAbstractNativeEventFilter>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QRadialGradient>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

#include <atomic>
#include <string>
#include <thread>

#include "config.hpp"
#include "win_integration.hpp"
#include "xyz_theme.hpp"

static constexpr const wchar_t* kPipeName = L"\\\\.\\pipe\\XYZ_WebPick_IPC_v1";
static constexpr const char* kMutexName = "XYZ_WebPick_Instance_Guard_v1";

// ============================================================================
// Global Low-Level Keyboard Hook (Clipboard Link Picker Hotkey)
// ============================================================================
class WebPickController;
static WebPickController* g_controller = nullptr;
static HHOOK g_kbdHook = nullptr;
static std::atomic<bool> g_hotkeyEnabled{true};
static std::atomic<UINT> g_hotkeyMod{MOD_ALT | MOD_SHIFT};
static std::atomic<UINT> g_hotkeyVk{0x4C}; // 'L'
static bool g_swallowKeyUp = false;

static LRESULT CALLBACK LowLevelKeyboardProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION && g_hotkeyEnabled.load(std::memory_order_relaxed)) {
        auto* pKey = reinterpret_cast<KBDLLHOOKSTRUCT*>(lParam);
        if (pKey->flags & LLKHF_INJECTED) {
            return CallNextHookEx(g_kbdHook, nCode, wParam, lParam);
        }

        const UINT targetVk = g_hotkeyVk.load(std::memory_order_relaxed);
        const UINT targetMod = g_hotkeyMod.load(std::memory_order_relaxed);

        if (wParam == WM_KEYUP || wParam == WM_SYSKEYUP) {
            if (pKey->vkCode == targetVk && g_swallowKeyUp) {
                g_swallowKeyUp = false;
                return 1;
            }
        }

        if (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN) {
            bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
            bool alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
            bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;

            bool match = (pKey->vkCode == targetVk) &&
                         (ctrl == ((targetMod & MOD_CONTROL) != 0)) &&
                         (alt == ((targetMod & MOD_ALT) != 0)) &&
                         (shift == ((targetMod & MOD_SHIFT) != 0));
            if (match) {
                g_swallowKeyUp = true;
                if (g_controller) {
                    QMetaObject::invokeMethod(reinterpret_cast<QObject*>(g_controller),
                                              "onClipboardHotkeyTriggered",
                                              Qt::QueuedConnection);
                }
                return 1;
            }
        }
    }
    return CallNextHookEx(g_kbdHook, nCode, wParam, lParam);
}

// ============================================================================
// Helper: Extended XYZ Glass Stylesheet (Tabs, Scrollbars, Cards)
// ============================================================================
static QString buildExtendedStyle(const XyzTokens& t) {
    QString base = XyzChameleon::buildStyleSheet(t);
    QString extra = QString(R"(
        QScrollBar:vertical {
            background: transparent;
            width: 6px;
            margin: 2px 0;
        }
        QScrollBar::handle:vertical {
            background: %1;
            border-radius: 3px;
            min-height: 24px;
        }
        QScrollBar::handle:vertical:hover {
            background: %2;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
            height: 0px;
        }
        QCheckBox {
            color: %3;
            spacing: 8px;
            font-size: 9pt;
            background: transparent;
        }
        QCheckBox::indicator {
            width: 15px;
            height: 15px;
            border-radius: 4px;
            border: 1px solid %4;
            background-color: %5;
        }
        QCheckBox::indicator:checked {
            background-color: %6;
            border: 1px solid %2;
        }
        QComboBox::drop-down {
            border: none;
            width: 22px;
        }
        QComboBox QAbstractItemView {
            background-color: %7;
            color: %8;
            selection-background-color: %6;
            selection-color: #FFFFFF;
            border: 1px solid %4;
            outline: none;
        }
        QPushButton#TabBtn {
            background-color: transparent;
            color: %9;
            border: 1px solid transparent;
            border-radius: 6px;
            padding: 5px 12px;
            min-height: 26px;
            font-weight: 600;
            font-size: 8.5pt;
        }
        QPushButton#TabBtn:hover {
            color: %8;
            background-color: rgba(255,255,255,14);
        }
        QPushButton#TabBtnActive {
            background-color: %6;
            color: %8;
            border: 1px solid %2;
            border-radius: 6px;
            padding: 5px 12px;
            min-height: 26px;
            font-weight: 700;
            font-size: 8.5pt;
        }
        QPushButton#MiniBtn {
            background-color: %10;
            color: %3;
            border: 1px solid rgba(255,255,255,28);
            border-radius: 5px;
            padding: 3px 9px;
            min-height: 22px;
            font-size: 8pt;
            font-weight: 600;
        }
        QPushButton#MiniBtn:hover {
            border: 1px solid %2;
            color: %8;
            background-color: %6;
        }
        QPushButton#DangerBtn {
            background-color: %11;
            color: %12;
            border: 1px solid %12;
            border-radius: 5px;
            padding: 3px 9px;
            min-height: 22px;
            font-size: 8pt;
            font-weight: 700;
        }
        QPushButton#DangerBtn:hover {
            background-color: %12;
            color: #0B0C10;
        }
        QLabel#DomainPill {
            background-color: %5;
            color: %2;
            border: 1px solid %4;
            border-radius: 5px;
            padding: 2px 8px;
            font-family: 'Consolas', monospace;
            font-size: 8pt;
            font-weight: 700;
        }
        QLabel#StatusOn {
            background-color: %13;
            color: %14;
            border: 1px solid %14;
            border-radius: 4px;
            padding: 2px 7px;
            font-family: 'Consolas', monospace;
            font-size: 7.5pt;
            font-weight: 700;
        }
        QLabel#StatusOff {
            background-color: %11;
            color: %12;
            border: 1px solid %12;
            border-radius: 4px;
            padding: 2px 7px;
            font-family: 'Consolas', monospace;
            font-size: 7.5pt;
            font-weight: 700;
        }
        QTextEdit#TelemetryLog {
            background-color: transparent;
            border: none;
            color: %3;
            font-family: 'Consolas', monospace;
            font-size: 8pt;
        }
    )")
        .arg(XyzChameleon::qrgba(t.rimEmissive, 90))
        .arg(t.rimEmissive.name())
        .arg(t.textSecondary.name())
        .arg(XyzChameleon::qrgba(t.rimEmissive, 110))
        .arg(XyzChameleon::qrgba(t.inputWell, 224))
        .arg(t.seedCore.name())
        .arg(t.bgAbyss.name())
        .arg(t.textPrimary.name())
        .arg(t.textMuted.name())
        .arg(XyzChameleon::qrgba(t.cardGlass, 185))
        .arg(t.semErrCore.name())
        .arg(t.semErrRim.name())
        .arg(t.semOnCore.name())
        .arg(t.semOnRim.name());

    return base + extra;
}

// ============================================================================
// Cursor-Tracking Radial Spotlight App Card (XYZ Rule #8)
// ============================================================================
class AppRowCard : public QWidget {
    Q_OBJECT
public:
    AppRowCard(const AppEntry& entry, int shortcutNumber, const XyzTokens& tokens, QWidget* parent = nullptr)
        : QWidget(parent), m_entry(entry), m_tokens(tokens) {
        setMouseTracking(true);
        setCursor(Qt::PointingHandCursor);
        setMinimumHeight(52);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

        auto* lay = new QHBoxLayout(this);
        lay->setContentsMargins(12, 8, 12, 8);
        lay->setSpacing(10);

        // Native App Icon
        auto* iconLbl = new QLabel(this);
        iconLbl->setFixedSize(26, 26);
        iconLbl->setAlignment(Qt::AlignCenter);
        QIcon ic = XyzWin::extractAppIcon(entry);
        if (!ic.isNull()) {
            iconLbl->setPixmap(ic.pixmap(24, 24));
        } else {
            iconLbl->setText(entry.name.left(1).toUpper());
            iconLbl->setStyleSheet(QString("background-color: %1; color: %2; border: 1px solid %3; border-radius: 6px; font-weight: 800; font-size: 10pt;")
                                       .arg(tokens.seedCore.name(), tokens.textPrimary.name(), tokens.rimEmissive.name()));
        }
        lay->addWidget(iconLbl);

        // Name + Executable Subtitle
        auto* infoCol = new QVBoxLayout();
        infoCol->setContentsMargins(0, 0, 0, 0);
        infoCol->setSpacing(1);

        auto* nameLbl = new QLabel(entry.name, this);
        nameLbl->setStyleSheet(QString("color: %1; font-weight: 700; font-size: 9.5pt; background: transparent;").arg(tokens.textPrimary.name()));
        infoCol->addWidget(nameLbl);

        QFileInfo fi(entry.exePath);
        QString sub = fi.fileName();
        if (entry.usage > 0) sub += QString("  |  %1 opens").arg(entry.usage);
        auto* subLbl = new QLabel(sub, this);
        subLbl->setStyleSheet(QString("color: %1; font-size: 7.8pt; background: transparent;").arg(tokens.textMuted.name()));
        infoCol->addWidget(subLbl);

        lay->addLayout(infoCol, 1);

        // Optional Private Mode Quick Launch Button
        if (!entry.privacyArgs.trimmed().isEmpty()) {
            auto* privBtn = new QPushButton("Private", this);
            privBtn->setObjectName("MiniBtn");
            privBtn->setToolTip(QString("Open in private mode (%1) or Shift+Click").arg(entry.privacyArgs));
            privBtn->setCursor(Qt::PointingHandCursor);
            connect(privBtn, &QPushButton::clicked, this, [this]() {
                emit activated(m_entry.id, true);
            });
            lay->addWidget(privBtn);
        }

        // Shortcut KeyBadge (1..9)
        if (shortcutNumber >= 1 && shortcutNumber <= 9) {
            auto* badge = new QLabel(QString::number(shortcutNumber), this);
            badge->setObjectName("KeyBadge");
            badge->setAlignment(Qt::AlignCenter);
            badge->setFixedWidth(26);
            lay->addWidget(badge);
        }
    }

    void setSelected(bool selected) {
        if (m_selected != selected) {
            m_selected = selected;
            update();
        }
    }

    QString appId() const { return m_entry.id; }

signals:
    void activated(const QString& appId, bool privateMode);
    void hovered(const QString& appId);

protected:
    void enterEvent(QEnterEvent*) override {
        m_hovered = true;
        emit hovered(m_entry.id);
        update();
    }

    void leaveEvent(QEvent*) override {
        m_hovered = false;
        update();
    }

    void mouseMoveEvent(QMouseEvent* e) override {
        m_mousePos = e->position();
        update();
    }

    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton) {
            bool priv = (e->modifiers() & Qt::ShiftModifier) != 0;
            emit activated(m_entry.id, priv);
            e->accept();
        }
    }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath path;
        path.addRoundedRect(r, 9.0, 9.0);
        p.setClipPath(path);

        // Base smoked card surface (Zone 0)
        QColor base = m_selected ? m_tokens.seedCore : m_tokens.cardGlass;
        base.setAlpha(m_selected ? 190 : 162);
        p.fillPath(path, base);

        // Cursor-tracking radial spotlight glow (Zone 1/3 hybrid, DeepGlow-safe)
        if (m_hovered) {
            QRadialGradient spot(m_mousePos, qMax(width() * 0.45, 110.0));
            QColor c0 = m_tokens.rimEmissive; c0.setAlpha(58);
            QColor c1 = m_tokens.seedCoreHover; c1.setAlpha(28);
            QColor c2 = m_tokens.cardGlass; c2.setAlpha(0);
            spot.setColorAt(0.0, c0);
            spot.setColorAt(0.45, c1);
            spot.setColorAt(1.0, c2);
            p.fillPath(path, spot);
        }

        // Perimeter border (Zone 3 rim when active/hovered)
        QColor border = (m_selected || m_hovered) ? m_tokens.rimEmissive : QColor(255, 255, 255, 28);
        if (m_selected && !m_hovered) border.setAlpha(210);
        p.setClipping(false);
        p.setPen(QPen(border, (m_selected || m_hovered) ? 1.3 : 1.0));
        p.drawRoundedRect(r, 9.0, 9.0);
    }

private:
    AppEntry m_entry;
    XyzTokens m_tokens;
    bool m_hovered = false;
    bool m_selected = false;
    QPointF m_mousePos{0, 0};
};

// ============================================================================
// Frameless Glass Dialog: Add / Edit Any App or Browser (Drag-and-Drop .exe)
// ============================================================================
class AddEditAppDialog : public QDialog {
    Q_OBJECT
public:
    AddEditAppDialog(const XyzTokens& tok, const QString& bgPath, const AppEntry* existing = nullptr, QWidget* parent = nullptr)
        : QDialog(parent), m_tokens(tok) {
        setWindowFlags(Qt::FramelessWindowHint | Qt::Dialog | Qt::WindowStaysOnTopHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setAcceptDrops(true);
        setFixedWidth(500);

        if (existing) m_result = *existing;

        auto* outer = new QVBoxLayout(this);
        outer->setContentsMargins(20, 20, 20, 20);

        auto* panel = new XyzGlassPanel(tok, bgPath, this);
        auto* shadow = new QGraphicsDropShadowEffect(panel);
        shadow->setBlurRadius(28);
        shadow->setColor(QColor(0, 0, 0, 205));
        shadow->setOffset(0, 8);
        panel->setGraphicsEffect(shadow);
        outer->addWidget(panel);

        auto* root = new QVBoxLayout(panel);
        root->setContentsMargins(18, 16, 18, 18);
        root->setSpacing(10);

        // Title bar
        auto* top = new QHBoxLayout();
        auto* title = new QLabel(existing ? "EDIT APP / BROWSER" : "ADD APP / BROWSER", panel);
        title->setObjectName("AppTitle");
        top->addWidget(title);
        top->addStretch();
        auto* closeBtn = new QPushButton("x", panel);
        closeBtn->setObjectName("TitleBtn");
        connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);
        top->addWidget(closeBtn);
        root->addLayout(top);

        auto* hint = new QLabel("Add any browser, media player, downloader, or script (.exe, .bat, .cmd, .lnk). You can also drag-and-drop an executable onto this window.", panel);
        hint->setObjectName("Subtext");
        hint->setWordWrap(true);
        root->addWidget(hint);

        auto* form = new QFrame(panel);
        form->setObjectName("InnerPanel");
        auto* fLay = new QVBoxLayout(form);
        fLay->setContentsMargins(14, 12, 14, 12);
        fLay->setSpacing(8);

        auto addFieldLabel = [&](const QString& text) {
            auto* l = new QLabel(text, form);
            l->setObjectName("Header");
            fLay->addWidget(l);
        };

        addFieldLabel("DISPLAY NAME");
        m_nameEdit = new QLineEdit(existing ? existing->name : "", form);
        m_nameEdit->setPlaceholderText("e.g. Floorp, Thorium Work, PotPlayer, VLC, yt-dlp");
        fLay->addWidget(m_nameEdit);

        addFieldLabel("EXECUTABLE PATH");
        auto* exeRow = new QHBoxLayout();
        m_exeEdit = new QLineEdit(existing ? existing->exePath : "", form);
        m_exeEdit->setPlaceholderText("C:\\Path\\To\\App.exe");
        exeRow->addWidget(m_exeEdit, 1);
        auto* browseExe = new QPushButton("Browse", form);
        browseExe->setObjectName("ActionBtn");
        connect(browseExe, &QPushButton::clicked, this, [this]() {
            QString path = QFileDialog::getOpenFileName(this, "Select Executable", "", "Programs (*.exe *.bat *.cmd *.lnk);;All Files (*.*)");
            if (!path.isEmpty()) applyDroppedPath(path);
        });
        exeRow->addWidget(browseExe);
        fLay->addLayout(exeRow);

        addFieldLabel("ARGUMENTS TEMPLATE (USE {url} FOR LINK)");
        m_argsEdit = new QLineEdit(existing ? (existing->argsTemplate.isEmpty() ? "{url}" : existing->argsTemplate) : "{url}", form);
        m_argsEdit->setPlaceholderText("{url} or --profile-directory=\"Profile 1\" {url}");
        fLay->addWidget(m_argsEdit);

        addFieldLabel("PRIVATE / SECONDARY ARGS (OPTIONAL)");
        m_privEdit = new QLineEdit(existing ? existing->privacyArgs : "", form);
        m_privEdit->setPlaceholderText("-private-window, --incognito, -inprivate");
        fLay->addWidget(m_privEdit);

        addFieldLabel("CUSTOM ICON PATH (OPTIONAL - AUTO USES EXE ICON)");
        auto* iconRow = new QHBoxLayout();
        m_iconEdit = new QLineEdit(existing ? existing->iconPath : "", form);
        m_iconEdit->setPlaceholderText("Leave empty to extract native icon from executable");
        iconRow->addWidget(m_iconEdit, 1);
        auto* browseIcon = new QPushButton("Browse", form);
        browseIcon->setObjectName("ActionBtn");
        connect(browseIcon, &QPushButton::clicked, this, [this]() {
            QString path = QFileDialog::getOpenFileName(this, "Select Icon", "", "Icons (*.ico *.png *.exe);;All Files (*.*)");
            if (!path.isEmpty()) m_iconEdit->setText(QDir::toNativeSeparators(path));
        });
        iconRow->addWidget(browseIcon);
        fLay->addLayout(iconRow);

        m_enabledCheck = new QCheckBox("Show this app in the quick picker list", form);
        m_enabledCheck->setChecked(existing ? existing->enabled : true);
        fLay->addWidget(m_enabledCheck);

        root->addWidget(form);

        m_errLabel = new QLabel("", panel);
        m_errLabel->setStyleSheet(QString("color: %1; font-size: 8pt; font-weight: 600;").arg(tok.semErrRim.name()));
        m_errLabel->setVisible(false);
        root->addWidget(m_errLabel);

        auto* foot = new QHBoxLayout();
        foot->addStretch();
        auto* cancelBtn = new QPushButton("Cancel", panel);
        cancelBtn->setObjectName("ActionBtn");
        connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
        auto* saveBtn = new QPushButton(existing ? "Save App" : "Add App", panel);
        connect(saveBtn, &QPushButton::clicked, this, &AddEditAppDialog::onSave);
        foot->addWidget(cancelBtn);
        foot->addWidget(saveBtn);
        root->addLayout(foot);

        setStyleSheet(buildExtendedStyle(tok));
    }

    AppEntry result() const { return m_result; }

protected:
    void dragEnterEvent(QDragEnterEvent* e) override {
        if (e->mimeData()->hasUrls()) e->acceptProposedAction();
    }

    void dropEvent(QDropEvent* e) override {
        const auto urls = e->mimeData()->urls();
        if (!urls.isEmpty()) {
            QString local = urls.first().toLocalFile();
            if (!local.isEmpty()) applyDroppedPath(local);
        }
    }

private:
    void applyDroppedPath(const QString& path) {
        QString native = QDir::toNativeSeparators(path);
        m_exeEdit->setText(native);
        QFileInfo fi(native);
        if (m_nameEdit->text().trimmed().isEmpty()) {
            QString base = fi.completeBaseName();
            if (!base.isEmpty()) base[0] = base[0].toUpper();
            m_nameEdit->setText(base);
        }
        if (m_privEdit->text().trimmed().isEmpty()) {
            m_privEdit->setText(XyzConfig::guessPrivacyArgs(native));
        }
    }

    void onSave() {
        QString name = m_nameEdit->text().trimmed();
        QString exe = m_exeEdit->text().trimmed();
        if (name.isEmpty() || exe.isEmpty()) {
            m_errLabel->setText("Display Name and Executable Path are required.");
            m_errLabel->setVisible(true);
            return;
        }
        if (m_result.id.isEmpty()) m_result.id = XyzConfig::makeId(name);
        m_result.name = name;
        m_result.exePath = QDir::toNativeSeparators(exe);
        m_result.argsTemplate = m_argsEdit->text().trimmed().isEmpty() ? "{url}" : m_argsEdit->text().trimmed();
        m_result.privacyArgs = m_privEdit->text().trimmed();
        m_result.iconPath = m_iconEdit->text().trimmed();
        m_result.enabled = m_enabledCheck->isChecked();
        accept();
    }

    XyzTokens m_tokens;
    AppEntry m_result;
    QLineEdit* m_nameEdit = nullptr;
    QLineEdit* m_exeEdit = nullptr;
    QLineEdit* m_argsEdit = nullptr;
    QLineEdit* m_privEdit = nullptr;
    QLineEdit* m_iconEdit = nullptr;
    QCheckBox* m_enabledCheck = nullptr;
    QLabel* m_errLabel = nullptr;
};

// ============================================================================
// Frameless Glass Popup: Instant Link Picker
// ============================================================================
class PickerPopup : public QWidget {
    Q_OBJECT
public:
    PickerPopup(AppConfig& cfg, const XyzTokens& tok, const QString& bgPath, QWidget* parent = nullptr)
        : QWidget(parent), m_cfg(cfg), m_tokens(tok), m_bgPath(bgPath) {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
        setAttribute(Qt::WA_TranslucentBackground);
        setFixedWidth(490);

        auto* outer = new QVBoxLayout(this);
        outer->setContentsMargins(20, 20, 20, 20);

        m_panel = new XyzGlassPanel(m_tokens, m_bgPath, this);
        auto* shadow = new QGraphicsDropShadowEffect(m_panel);
        shadow->setBlurRadius(32);
        shadow->setColor(QColor(0, 0, 0, 210));
        shadow->setOffset(0, 10);
        m_panel->setGraphicsEffect(shadow);
        outer->addWidget(m_panel);

        auto* root = new QVBoxLayout(m_panel);
        root->setContentsMargins(16, 14, 16, 16);
        root->setSpacing(10);

        // 1. Custom Frameless TitleBar
        auto* titleRow = new QHBoxLayout();
        titleRow->setSpacing(8);
        auto* titleLbl = new QLabel("XYZ WEB PICK", m_panel);
        titleLbl->setObjectName("AppTitle");
        titleRow->addWidget(titleLbl);

        auto* verLbl = new QLabel("v1.0", m_panel);
        verLbl->setObjectName("VersionTag");
        titleRow->addWidget(verLbl);

        titleRow->addStretch();

        m_domainPill = new QLabel("READY", m_panel);
        m_domainPill->setObjectName("DomainPill");
        titleRow->addWidget(m_domainPill);

        auto* mgrTopBtn = new QPushButton("?", m_panel);
        mgrTopBtn->setObjectName("TitleBtn");
        mgrTopBtn->setToolTip("Open Manager & Settings");
        connect(mgrTopBtn, &QPushButton::clicked, this, [this]() {
            hide();
            emit requestManage();
        });
        titleRow->addWidget(mgrTopBtn);

        auto* closeBtn = new QPushButton("x", m_panel);
        closeBtn->setObjectName("TitleBtn");
        closeBtn->setToolTip("Dismiss (Esc)");
        connect(closeBtn, &QPushButton::clicked, this, &PickerPopup::hide);
        titleRow->addWidget(closeBtn);
        root->addLayout(titleRow);

        // 2. Editable URL Bar + Instant Copy / Paste / Clean Controls
        auto* urlFrame = new QFrame(m_panel);
        urlFrame->setObjectName("InnerPanel");
        auto* urlLay = new QVBoxLayout(urlFrame);
        urlLay->setContentsMargins(10, 9, 10, 9);
        urlLay->setSpacing(7);

        m_urlEdit = new QLineEdit(urlFrame);
        m_urlEdit->setPlaceholderText("Paste or type any link (https://...)");
        connect(m_urlEdit, &QLineEdit::textChanged, this, &PickerPopup::updateDomainDisplay);
        connect(m_urlEdit, &QLineEdit::returnPressed, this, [this]() { launchSelected(false); });
        urlLay->addWidget(m_urlEdit);

        auto* urlTools = new QHBoxLayout();
        urlTools->setSpacing(6);

        auto* copyBtn = new QPushButton("Copy Link [C]", urlFrame);
        copyBtn->setObjectName("MiniBtn");
        connect(copyBtn, &QPushButton::clicked, this, &PickerPopup::onCopyLink);
        urlTools->addWidget(copyBtn);

        auto* pasteBtn = new QPushButton("From Clipboard", urlFrame);
        pasteBtn->setObjectName("MiniBtn");
        connect(pasteBtn, &QPushButton::clicked, this, &PickerPopup::onPasteClipboard);
        urlTools->addWidget(pasteBtn);

        auto* cleanBtn = new QPushButton("Clean Trackers", urlFrame);
        cleanBtn->setObjectName("MiniBtn");
        cleanBtn->setToolTip("Strip utm_*, fbclid, gclid, and unwrap redirect links locally");
        connect(cleanBtn, &QPushButton::clicked, this, &PickerPopup::onCleanUrl);
        urlTools->addWidget(cleanBtn);

        urlTools->addStretch();
        urlLay->addLayout(urlTools);
        root->addWidget(urlFrame);

        // 3. Scrollable App Cards Container
        m_scroll = new QScrollArea(m_panel);
        m_scroll->setWidgetResizable(true);
        m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_scroll->setMaximumHeight(360);
        m_scroll->viewport()->setStyleSheet("background: transparent;");

        m_listHost = new QWidget(m_scroll);
        m_listHost->setStyleSheet("background: transparent;");
        m_listLayout = new QVBoxLayout(m_listHost);
        m_listLayout->setContentsMargins(0, 0, 2, 0);
        m_listLayout->setSpacing(6);
        m_scroll->setWidget(m_listHost);
        root->addWidget(m_scroll);

        // 4. Inline "Always Open Domain In Selected App" Checkbox
        m_alwaysDomainCheck = new QCheckBox("Always open this domain with the chosen app", m_panel);
        m_alwaysDomainCheck->setVisible(false);
        root->addWidget(m_alwaysDomainCheck);

        // 5. Footer Controls
        auto* foot = new QHBoxLayout();
        foot->setSpacing(8);

        auto* addAppBtn = new QPushButton("+ Add App", m_panel);
        addAppBtn->setObjectName("ActionBtn");
        connect(addAppBtn, &QPushButton::clicked, this, [this]() {
            m_suspendFocusClose = true;
            emit requestQuickAddApp();
            m_suspendFocusClose = false;
        });
        foot->addWidget(addAppBtn);

        auto* manageBtn = new QPushButton("Manage & Rules", m_panel);
        manageBtn->setObjectName("ActionBtn");
        connect(manageBtn, &QPushButton::clicked, this, [this]() {
            hide();
            emit requestManage();
        });
        foot->addWidget(manageBtn);

        foot->addStretch();

        auto* openBtn = new QPushButton("Open Selected", m_panel);
        connect(openBtn, &QPushButton::clicked, this, [this]() { launchSelected(false); });
        foot->addWidget(openBtn);
        root->addLayout(foot);

        applyTheme(m_tokens, m_bgPath);
    }

    void applyTheme(const XyzTokens& tok, const QString& bgPath) {
        m_tokens = tok;
        m_bgPath = bgPath;
        QPixmap pm;
        if (!bgPath.isEmpty() && QFile::exists(bgPath)) pm.load(bgPath);
        m_panel->setTokensAndBg(tok, pm);
        setStyleSheet(buildExtendedStyle(tok));
        rebuildCards();
    }

    void rebuildCards() {
        while (QLayoutItem* item = m_listLayout->takeAt(0)) {
            if (QWidget* w = item->widget()) w->deleteLater();
            delete item;
        }
        m_cards.clear();
        m_enabledIds.clear();

        int num = 1;
        for (const auto& app : m_cfg.apps) {
            if (!app.enabled) continue;
            auto* card = new AppRowCard(app, num, m_tokens, m_listHost);
            connect(card, &AppRowCard::activated, this, &PickerPopup::onCardActivated);
            connect(card, &AppRowCard::hovered, this, [this](const QString& id) {
                int idx = m_enabledIds.indexOf(id);
                if (idx >= 0) setSelectedIndex(idx);
            });
            m_listLayout->addWidget(card);
            m_cards.append(card);
            m_enabledIds.append(app.id);
            ++num;
        }

        if (m_cards.isEmpty()) {
            auto* emptyLbl = new QLabel("No apps configured yet. Click '+ Add App' below to add any browser or executable.", m_listHost);
            emptyLbl->setObjectName("Subtext");
            emptyLbl->setWordWrap(true);
            emptyLbl->setAlignment(Qt::AlignCenter);
            emptyLbl->setMinimumHeight(60);
            m_listLayout->addWidget(emptyLbl);
        }

        m_selectedIdx = m_cards.isEmpty() ? -1 : 0;
        updateCardSelection();

        int idealScrollH = qBound(76, static_cast<int>(m_cards.size()) * 58 + 4, 348);
        m_scroll->setFixedHeight(idealScrollH);
        adjustSize();
    }

    void showForUrl(const QString& url) {
        QString finalUrl = m_cfg.autoCleanUrls ? XyzConfig::cleanUrlLocal(url) : url.trimmed();
        m_urlEdit->setText(finalUrl);
        m_alwaysDomainCheck->setChecked(false);
        updateDomainDisplay(finalUrl);
        rebuildCards();

        // Position at mouse cursor or screen center, clamped strictly inside screen geometry
        QPoint cursorPos = QCursor::pos();
        QScreen* screen = QGuiApplication::screenAt(cursorPos);
        if (!screen) screen = QGuiApplication::primaryScreen();
        QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);

        adjustSize();
        QSize sz = sizeHint();
        int x = 0, y = 0;
        if (m_cfg.popupPosition == 0) {
            x = cursorPos.x() - sz.width() / 2;
            y = cursorPos.y() - 56;
        } else {
            x = avail.left() + (avail.width() - sz.width()) / 2;
            y = avail.top() + (avail.height() - sz.height()) / 2;
        }
        x = qBound(avail.left(), x, avail.right() - sz.width());
        y = qBound(avail.top(), y, avail.bottom() - sz.height());
        move(x, y);

        m_justShown = true;
        show();
        raise();
        activateWindow();
        setFocus();
        QTimer::singleShot(200, this, [this]() { m_justShown = false; });
    }

    void setSuspendFocusClose(bool s) { m_suspendFocusClose = s; }

signals:
    void appChosen(const QString& appId, const QString& url, bool privateMode, bool rememberDomain);
    void urlCopied(const QString& url);
    void requestManage();
    void requestQuickAddApp();

protected:
    void keyPressEvent(QKeyEvent* e) override {
        if (e->key() == Qt::Key_Escape) {
            hide();
            return;
        }
        // Only intercept single-key shortcuts when URL input does NOT have focus
        if (!m_urlEdit->hasFocus()) {
            if (e->key() >= Qt::Key_1 && e->key() <= Qt::Key_9) {
                int idx = e->key() - Qt::Key_1;
                if (idx >= 0 && idx < m_enabledIds.size()) {
                    bool priv = (e->modifiers() & Qt::ShiftModifier) != 0;
                    onCardActivated(m_enabledIds[idx], priv);
                    return;
                }
            }
            if (e->key() == Qt::Key_C) {
                onCopyLink();
                return;
            }
            if (e->key() == Qt::Key_Up) {
                if (!m_cards.isEmpty()) setSelectedIndex((m_selectedIdx - 1 + m_cards.size()) % m_cards.size());
                return;
            }
            if (e->key() == Qt::Key_Down) {
                if (!m_cards.isEmpty()) setSelectedIndex((m_selectedIdx + 1) % m_cards.size());
                return;
            }
            if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
                bool priv = (e->modifiers() & Qt::ShiftModifier) != 0;
                launchSelected(priv);
                return;
            }
        }
        QWidget::keyPressEvent(e);
    }

    bool event(QEvent* e) override {
        if (e->type() == QEvent::WindowDeactivate) {
            if (m_cfg.autoCloseOnFocusLost && !m_justShown && !m_suspendFocusClose && isVisible()) {
                QTimer::singleShot(90, this, [this]() {
                    if (m_cfg.autoCloseOnFocusLost && !m_suspendFocusClose && !isActiveWindow()) {
                        hide();
                    }
                });
            }
        }
        return QWidget::event(e);
    }

private:
    void setSelectedIndex(int idx) {
        m_selectedIdx = idx;
        updateCardSelection();
    }

    void updateCardSelection() {
        for (int i = 0; i < m_cards.size(); ++i) {
            m_cards[i]->setSelected(i == m_selectedIdx);
        }
    }

    void updateDomainDisplay(const QString& text) {
        QString host = XyzConfig::extractDisplayHost(text);
        if (!host.isEmpty()) {
            m_domainPill->setText(host.left(28));
            m_alwaysDomainCheck->setText(QString("Always open %1 with the chosen app").arg(host));
            m_alwaysDomainCheck->setVisible(true);
        } else {
            m_domainPill->setText("NO LINK");
            m_alwaysDomainCheck->setVisible(false);
        }
    }

    void onCardActivated(const QString& appId, bool privateMode) {
        QString url = m_urlEdit->text().trimmed();
        bool remember = m_alwaysDomainCheck->isVisible() && m_alwaysDomainCheck->isChecked();
        hide();
        emit appChosen(appId, url, privateMode, remember);
    }

    void launchSelected(bool privateMode) {
        if (m_selectedIdx >= 0 && m_selectedIdx < m_enabledIds.size()) {
            onCardActivated(m_enabledIds[m_selectedIdx], privateMode);
        }
    }

    void onCopyLink() {
        QString url = m_urlEdit->text().trimmed();
        if (url.isEmpty()) return;
        XyzWin::setSysClipboardText(url);
        hide();
        emit urlCopied(url);
    }

    void onPasteClipboard() {
        QString clip = XyzWin::getSysClipboardText();
        QString extracted = XyzConfig::extractUrlFromText(clip);
        m_urlEdit->setText(extracted.isEmpty() ? clip.trimmed() : extracted);
    }

    void onCleanUrl() {
        QString cleaned = XyzConfig::cleanUrlLocal(m_urlEdit->text());
        m_urlEdit->setText(cleaned);
    }

    AppConfig& m_cfg;
    XyzTokens m_tokens;
    QString m_bgPath;
    XyzGlassPanel* m_panel = nullptr;
    QLabel* m_domainPill = nullptr;
    QLineEdit* m_urlEdit = nullptr;
    QScrollArea* m_scroll = nullptr;
    QWidget* m_listHost = nullptr;
    QVBoxLayout* m_listLayout = nullptr;
    QCheckBox* m_alwaysDomainCheck = nullptr;
    QVector<AppRowCard*> m_cards;
    QStringList m_enabledIds;
    int m_selectedIdx = -1;
    bool m_justShown = false;
    bool m_suspendFocusClose = false;
};

// ============================================================================
// Frameless Glass Studio Window: Manage Apps, Rules, System & Theme
// ============================================================================
class ManageWindow : public QMainWindow {
    Q_OBJECT
public:
    ManageWindow(AppConfig& cfg, const XyzTokens& tok, const QString& bgPath, QWidget* parent = nullptr)
        : QMainWindow(parent), m_cfg(cfg), m_tokens(tok), m_bgPath(bgPath) {
        setWindowFlags(Qt::FramelessWindowHint | Qt::Window);
        setAttribute(Qt::WA_TranslucentBackground);
        setAcceptDrops(true);
        setWindowTitle("XYZ Web Pick");
        resize(760, 680);

        auto* central = new QWidget(this);
        auto* outer = new QVBoxLayout(central);
        outer->setContentsMargins(20, 20, 20, 20);

        m_panel = new XyzGlassPanel(m_tokens, m_bgPath, central);
        auto* shadow = new QGraphicsDropShadowEffect(m_panel);
        shadow->setBlurRadius(30);
        shadow->setColor(QColor(0, 0, 0, 205));
        shadow->setOffset(0, 10);
        m_panel->setGraphicsEffect(shadow);
        outer->addWidget(m_panel);
        setCentralWidget(central);

        auto* root = new QVBoxLayout(m_panel);
        root->setContentsMargins(20, 16, 20, 18);
        root->setSpacing(12);

        // 1. Titlebar
        auto* titleBar = new QHBoxLayout();
        titleBar->setSpacing(8);
        auto* appTitle = new QLabel("XYZ WEB PICK", m_panel);
        appTitle->setObjectName("AppTitle");
        titleBar->addWidget(appTitle);

        auto* verTag = new QLabel("v1.0 PORTABLE", m_panel);
        verTag->setObjectName("VersionTag");
        titleBar->addWidget(verTag);

        m_seedPill = new QLabel(m_tokens.seedName, m_panel);
        m_seedPill->setObjectName("KeyBadge");
        titleBar->addWidget(m_seedPill);

        titleBar->addStretch();

        auto* pickClipBtn = new QPushButton("Pick Clipboard", m_panel);
        pickClipBtn->setObjectName("MiniBtn");
        connect(pickClipBtn, &QPushButton::clicked, this, &ManageWindow::requestPickClipboard);
        titleBar->addWidget(pickClipBtn);

        auto* minBtn = new QPushButton("-", m_panel);
        minBtn->setObjectName("TitleBtn");
        connect(minBtn, &QPushButton::clicked, this, &QWidget::showMinimized);
        titleBar->addWidget(minBtn);

        auto* closeBtn = new QPushButton("x", m_panel);
        closeBtn->setObjectName("TitleBtn");
        closeBtn->setToolTip("Minimize to System Tray");
        connect(closeBtn, &QPushButton::clicked, this, &QWidget::hide);
        titleBar->addWidget(closeBtn);
        root->addLayout(titleBar);

        // 2. Navigation Tabs
        auto* navRow = new QHBoxLayout();
        navRow->setSpacing(6);
        m_tabApps = new QPushButton("Apps & Browsers", m_panel);
        m_tabRules = new QPushButton("Domain Rules", m_panel);
        m_tabSystem = new QPushButton("System & Theme", m_panel);
        connect(m_tabApps, &QPushButton::clicked, this, [this]() { switchTab(0); });
        connect(m_tabRules, &QPushButton::clicked, this, [this]() { switchTab(1); });
        connect(m_tabSystem, &QPushButton::clicked, this, [this]() { switchTab(2); });
        navRow->addWidget(m_tabApps);
        navRow->addWidget(m_tabRules);
        navRow->addWidget(m_tabSystem);
        navRow->addStretch();
        root->addLayout(navRow);

        // 3. Stacked Pages
        m_stack = new QStackedWidget(m_panel);
        m_stack->setStyleSheet("background: transparent;");
        m_stack->addWidget(buildAppsPage());
        m_stack->addWidget(buildRulesPage());
        m_stack->addWidget(buildSystemPage());
        root->addWidget(m_stack, 1);

        // 4. Fixed-Height Scrollable Telemetry HUD (XYZ Rule #2)
        auto* hudFrame = new QFrame(m_panel);
        hudFrame->setObjectName("ActiveHUD");
        hudFrame->setFixedHeight(94);
        auto* hudLay = new QVBoxLayout(hudFrame);
        hudLay->setContentsMargins(12, 6, 12, 6);
        hudLay->setSpacing(2);
        auto* hudTitle = new QLabel("LIVE TELEMETRY HUD", hudFrame);
        hudTitle->setObjectName("Header");
        hudLay->addWidget(hudTitle);
        m_logBox = new QTextEdit(hudFrame);
        m_logBox->setObjectName("TelemetryLog");
        m_logBox->setReadOnly(true);
        hudLay->addWidget(m_logBox, 1);
        root->addWidget(hudFrame);

        switchTab(0);
        applyTheme(m_tokens, m_bgPath);
        refreshAll();
    }

    void applyTheme(const XyzTokens& tok, const QString& bgPath) {
        m_tokens = tok;
        m_bgPath = bgPath;
        QPixmap pm;
        if (!bgPath.isEmpty() && QFile::exists(bgPath)) pm.load(bgPath);
        m_panel->setTokensAndBg(tok, pm);
        m_seedPill->setText(tok.seedName);
        setStyleSheet(buildExtendedStyle(tok));
    }

    void log(const QString& msg) {
        const QString stamp = QDateTime::currentDateTime().toString("HH:mm:ss");
        m_logBox->append(QString("[%1] %2").arg(stamp, msg));
        auto* sb = m_logBox->verticalScrollBar();
        if (sb) sb->setValue(sb->maximum());
    }

    void refreshAll() {
        refreshAppsList();
        refreshRulesList();
        refreshSystemStatuses();
    }

signals:
    void configChanged();
    void themeChanged();
    void requestPickClipboard();
    void requestTestPicker(const QString& sampleUrl);

protected:
    void dragEnterEvent(QDragEnterEvent* e) override {
        if (e->mimeData()->hasUrls()) e->acceptProposedAction();
    }

    void dropEvent(QDropEvent* e) override {
        const auto urls = e->mimeData()->urls();
        if (urls.isEmpty()) return;
        QString local = urls.first().toLocalFile();
        if (local.endsWith(".exe", Qt::CaseInsensitive) ||
            local.endsWith(".bat", Qt::CaseInsensitive) ||
            local.endsWith(".cmd", Qt::CaseInsensitive) ||
            local.endsWith(".lnk", Qt::CaseInsensitive)) {
            AppEntry draft;
            QFileInfo fi(local);
            draft.name = fi.completeBaseName();
            if (!draft.name.isEmpty()) draft.name[0] = draft.name[0].toUpper();
            draft.exePath = QDir::toNativeSeparators(local);
            draft.argsTemplate = "{url}";
            draft.privacyArgs = XyzConfig::guessPrivacyArgs(local);
            draft.enabled = true;
            openAddEditDialog(&draft, -1);
        }
    }

private:
    void switchTab(int idx) {
        m_stack->setCurrentIndex(idx);
        m_tabApps->setObjectName(idx == 0 ? "TabBtnActive" : "TabBtn");
        m_tabRules->setObjectName(idx == 1 ? "TabBtnActive" : "TabBtn");
        m_tabSystem->setObjectName(idx == 2 ? "TabBtnActive" : "TabBtn");
        for (auto* b : {m_tabApps, m_tabRules, m_tabSystem}) {
            b->style()->unpolish(b);
            b->style()->polish(b);
        }
        if (idx == 2) refreshSystemStatuses();
    }

    // --- Page 0: Apps & Browsers ---
    QWidget* buildAppsPage() {
        auto* page = new QWidget(m_panel);
        auto* lay = new QVBoxLayout(page);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(10);

        auto* bar = new QHBoxLayout();
        auto* addBtn = new QPushButton("+ Add Custom App", page);
        connect(addBtn, &QPushButton::clicked, this, [this]() { openAddEditDialog(nullptr, -1); });
        bar->addWidget(addBtn);

        auto* scanBtn = new QPushButton("Auto-Scan Browsers", page);
        scanBtn->setObjectName("ActionBtn");
        connect(scanBtn, &QPushButton::clicked, this, &ManageWindow::onScanBrowsers);
        bar->addWidget(scanBtn);

        auto* testBtn = new QPushButton("Test Picker Popup", page);
        testBtn->setObjectName("ActionBtn");
        connect(testBtn, &QPushButton::clicked, this, [this]() {
            emit requestTestPicker("https://github.com/trending?utm_source=test");
        });
        bar->addWidget(testBtn);

        bar->addStretch();
        auto* dropHint = new QLabel("Tip: Drag & drop any .exe here", page);
        dropHint->setObjectName("Subtext");
        bar->addWidget(dropHint);
        lay->addLayout(bar);

        auto* scroll = new QScrollArea(page);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->viewport()->setStyleSheet("background: transparent;");

        m_appsHost = new QWidget(scroll);
        m_appsHost->setStyleSheet("background: transparent;");
        m_appsLayout = new QVBoxLayout(m_appsHost);
        m_appsLayout->setContentsMargins(0, 0, 4, 0);
        m_appsLayout->setSpacing(6);
        m_appsLayout->addStretch();
        scroll->setWidget(m_appsHost);
        lay->addWidget(scroll, 1);

        return page;
    }

    void refreshAppsList() {
        while (QLayoutItem* item = m_appsLayout->takeAt(0)) {
            if (QWidget* w = item->widget()) w->deleteLater();
            delete item;
        }

        for (int i = 0; i < m_cfg.apps.size(); ++i) {
            const auto& app = m_cfg.apps[i];
            auto* card = new QFrame(m_appsHost);
            card->setObjectName("InnerPanel");
            auto* row = new QHBoxLayout(card);
            row->setContentsMargins(12, 8, 12, 8);
            row->setSpacing(8);

            auto* icLbl = new QLabel(card);
            icLbl->setFixedSize(24, 24);
            QIcon ic = XyzWin::extractAppIcon(app);
            if (!ic.isNull()) icLbl->setPixmap(ic.pixmap(22, 22));
            row->addWidget(icLbl);

            auto* info = new QVBoxLayout();
            info->setSpacing(1);
            auto* nameRow = new QHBoxLayout();
            nameRow->setSpacing(6);
            auto* nLbl = new QLabel(app.name, card);
            nLbl->setStyleSheet(QString("color: %1; font-weight: 700; font-size: 9.5pt;").arg(m_tokens.textPrimary.name()));
            nameRow->addWidget(nLbl);
            auto* statePill = new QLabel(app.enabled ? "ON" : "OFF", card);
            statePill->setObjectName(app.enabled ? "StatusOn" : "StatusOff");
            nameRow->addWidget(statePill);
            nameRow->addStretch();
            info->addLayout(nameRow);

            auto* pLbl = new QLabel(app.exePath, card);
            pLbl->setObjectName("Subtext");
            info->addWidget(pLbl);
            row->addLayout(info, 1);

            auto* upBtn = new QPushButton("Up", card);
            upBtn->setObjectName("MiniBtn");
            upBtn->setEnabled(i > 0);
            connect(upBtn, &QPushButton::clicked, this, [this, i]() {
                std::swap(m_cfg.apps[i], m_cfg.apps[i - 1]);
                saveAndNotify("Moved app up: " + m_cfg.apps[i - 1].name);
            });
            row->addWidget(upBtn);

            auto* dnBtn = new QPushButton("Down", card);
            dnBtn->setObjectName("MiniBtn");
            dnBtn->setEnabled(i < m_cfg.apps.size() - 1);
            connect(dnBtn, &QPushButton::clicked, this, [this, i]() {
                std::swap(m_cfg.apps[i], m_cfg.apps[i + 1]);
                saveAndNotify("Moved app down: " + m_cfg.apps[i + 1].name);
            });
            row->addWidget(dnBtn);

            auto* editBtn = new QPushButton("Edit", card);
            editBtn->setObjectName("MiniBtn");
            connect(editBtn, &QPushButton::clicked, this, [this, i]() {
                openAddEditDialog(&m_cfg.apps[i], i);
            });
            row->addWidget(editBtn);

            auto* delBtn = new QPushButton("Remove", card);
            delBtn->setObjectName("DangerBtn");
            connect(delBtn, &QPushButton::clicked, this, [this, i]() {
                QString removed = m_cfg.apps[i].name;
                m_cfg.apps.removeAt(i);
                saveAndNotify("Removed app: " + removed);
            });
            row->addWidget(delBtn);

            m_appsLayout->addWidget(card);
        }
        m_appsLayout->addStretch();
    }

    void openAddEditDialog(const AppEntry* existing, int editIndex) {
        AddEditAppDialog dlg(m_tokens, m_bgPath, existing, this);
        if (dlg.exec() == QDialog::Accepted) {
            AppEntry res = dlg.result();
            if (editIndex >= 0 && editIndex < m_cfg.apps.size()) {
                m_cfg.apps[editIndex] = res;
                saveAndNotify("Updated app: " + res.name);
            } else {
                m_cfg.apps.append(res);
                saveAndNotify("Added app: " + res.name);
            }
        }
    }

    void onScanBrowsers() {
        auto added = XyzWin::scanInstalledBrowsers(m_cfg.apps);
        if (added.isEmpty()) {
            log("Browser scan complete: no new browsers found.");
            XyzGhostToast::showToast(m_tokens, "Browser Scan", "All installed browsers are already listed.");
            return;
        }
        for (const auto& a : added) m_cfg.apps.append(a);
        saveAndNotify(QString("Auto-scan added %1 browser(s).").arg(added.size()));
    }

    // --- Page 1: Domain Rules ---
    QWidget* buildRulesPage() {
        auto* page = new QWidget(m_panel);
        auto* lay = new QVBoxLayout(page);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(10);

        auto* topCard = new QFrame(page);
        topCard->setObjectName("InnerPanel");
        auto* tLay = new QVBoxLayout(topCard);
        tLay->setContentsMargins(12, 10, 12, 10);
        tLay->setSpacing(8);

        m_rulesEnableCheck = new QCheckBox("Enable automatic domain routing rules (Hold Shift on click to force picker)", topCard);
        connect(m_rulesEnableCheck, &QCheckBox::toggled, this, [this](bool on) {
            m_cfg.rulesEnabled = on;
            XyzConfig::save(m_cfg);
            emit configChanged();
        });
        tLay->addWidget(m_rulesEnableCheck);

        auto* addRow = new QHBoxLayout();
        addRow->setSpacing(6);

        m_ruleTypeCombo = new QComboBox(topCard);
        m_ruleTypeCombo->addItem("Domain", "domain");
        m_ruleTypeCombo->addItem("Contains", "contains");
        m_ruleTypeCombo->addItem("Prefix", "prefix");
        m_ruleTypeCombo->addItem("Regex", "regex");
        m_ruleTypeCombo->setFixedWidth(105);
        addRow->addWidget(m_ruleTypeCombo);

        m_rulePatternEdit = new QLineEdit(topCard);
        m_rulePatternEdit->setPlaceholderText("e.g. cdn.discordapp.com or github.com");
        addRow->addWidget(m_rulePatternEdit, 1);

        m_ruleAppCombo = new QComboBox(topCard);
        m_ruleAppCombo->setMinimumWidth(145);
        addRow->addWidget(m_ruleAppCombo);

        auto* addRuleBtn = new QPushButton("+ Add Rule", topCard);
        connect(addRuleBtn, &QPushButton::clicked, this, &ManageWindow::onAddRule);
        addRow->addWidget(addRuleBtn);

        tLay->addLayout(addRow);
        lay->addWidget(topCard);

        auto* scroll = new QScrollArea(page);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->viewport()->setStyleSheet("background: transparent;");

        m_rulesHost = new QWidget(scroll);
        m_rulesHost->setStyleSheet("background: transparent;");
        m_rulesLayout = new QVBoxLayout(m_rulesHost);
        m_rulesLayout->setContentsMargins(0, 0, 4, 0);
        m_rulesLayout->setSpacing(6);
        m_rulesLayout->addStretch();
        scroll->setWidget(m_rulesHost);
        lay->addWidget(scroll, 1);

        return page;
    }

    void refreshRulesList() {
        m_rulesEnableCheck->blockSignals(true);
        m_rulesEnableCheck->setChecked(m_cfg.rulesEnabled);
        m_rulesEnableCheck->blockSignals(false);

        m_ruleAppCombo->clear();
        QMap<QString, QString> idToName;
        for (const auto& a : m_cfg.apps) {
            m_ruleAppCombo->addItem(a.name, a.id);
            idToName.insert(a.id, a.name);
        }

        while (QLayoutItem* item = m_rulesLayout->takeAt(0)) {
            if (QWidget* w = item->widget()) w->deleteLater();
            delete item;
        }

        if (m_cfg.rules.isEmpty()) {
            auto* empty = new QLabel("No routing rules configured. Every link opens the instant picker.", m_rulesHost);
            empty->setObjectName("Subtext");
            empty->setAlignment(Qt::AlignCenter);
            empty->setMinimumHeight(48);
            m_rulesLayout->addWidget(empty);
        } else {
            for (int i = 0; i < m_cfg.rules.size(); ++i) {
                const auto& r = m_cfg.rules[i];
                auto* card = new QFrame(m_rulesHost);
                card->setObjectName("InnerPanel");
                auto* row = new QHBoxLayout(card);
                row->setContentsMargins(12, 7, 12, 7);
                row->setSpacing(8);

                auto* typeBadge = new QLabel(r.type.toUpper(), card);
                typeBadge->setObjectName("KeyBadge");
                row->addWidget(typeBadge);

                auto* patLbl = new QLabel(r.pattern, card);
                patLbl->setStyleSheet(QString("color: %1; font-family: 'Consolas', monospace; font-weight: 600;").arg(m_tokens.textPrimary.name()));
                row->addWidget(patLbl, 1);

                auto* arrowLbl = new QLabel("->", card);
                arrowLbl->setObjectName("Subtext");
                row->addWidget(arrowLbl);

                auto* appLbl = new QLabel(idToName.value(r.appId, "Unknown App"), card);
                appLbl->setObjectName("DomainPill");
                row->addWidget(appLbl);

                auto* delBtn = new QPushButton("Delete", card);
                delBtn->setObjectName("DangerBtn");
                connect(delBtn, &QPushButton::clicked, this, [this, i]() {
                    QString pat = m_cfg.rules[i].pattern;
                    m_cfg.rules.removeAt(i);
                    saveAndNotify("Deleted rule: " + pat);
                });
                row->addWidget(delBtn);

                m_rulesLayout->addWidget(card);
            }
        }
        m_rulesLayout->addStretch();
    }

    void onAddRule() {
        QString pat = m_rulePatternEdit->text().trimmed();
        QString appId = m_ruleAppCombo->currentData().toString();
        if (pat.isEmpty() || appId.isEmpty()) return;

        DomainRule r;
        r.type = m_ruleTypeCombo->currentData().toString();
        r.pattern = pat;
        r.appId = appId;
        r.enabled = true;
        m_cfg.rules.append(r);
        m_rulePatternEdit->clear();
        saveAndNotify("Added rule: " + pat);
    }

    // --- Page 2: System & Theme ---
    QWidget* buildSystemPage() {
        auto* scroll = new QScrollArea(m_panel);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->viewport()->setStyleSheet("background: transparent;");

        auto* host = new QWidget(scroll);
        host->setStyleSheet("background: transparent;");
        auto* lay = new QVBoxLayout(host);
        lay->setContentsMargins(0, 0, 4, 0);
        lay->setSpacing(10);

        // Card A: Windows Integration (Browser Registration, PATH Injection, Startup)
        auto* sysCard = new QFrame(host);
        sysCard->setObjectName("InnerPanel");
        auto* sLay = new QVBoxLayout(sysCard);
        sLay->setContentsMargins(14, 12, 14, 12);
        sLay->setSpacing(8);

        auto* sysHdr = new QLabel("WINDOWS SYSTEM INTEGRATION", sysCard);
        sysHdr->setObjectName("Header");
        sLay->addWidget(sysHdr);

        // Row 1: Browser Registration
        auto* regRow = new QHBoxLayout();
        regRow->addWidget(new QLabel("Windows Browser Registration:", sysCard));
        m_regBadge = new QLabel("CHECKING", sysCard);
        regRow->addWidget(m_regBadge);
        regRow->addStretch();
        auto* regBtn = new QPushButton("Register / Repair", sysCard);
        regBtn->setObjectName("MiniBtn");
        connect(regBtn, &QPushButton::clicked, this, [this]() {
            QString scope;
            if (XyzWin::registerAsWindowsBrowser(XyzConfig::getRootLauncherPath(), &scope)) {
                log("Registered XYZ Web Pick in Windows Registry (" + scope + ").");
                refreshSystemStatuses();
            } else {
                log("ERROR: Failed to write browser registration keys.");
            }
        });
        regRow->addWidget(regBtn);

        auto* defBtn = new QPushButton("Open Default Apps", sysCard);
        connect(defBtn, &QPushButton::clicked, this, []() { XyzWin::openWindowsDefaultApps(); });
        regRow->addWidget(defBtn);
        sLay->addLayout(regRow);

        // Row 2: PATH Injection
        auto* pathRow = new QHBoxLayout();
        pathRow->addWidget(new QLabel("PC PATH Injection (xyzpick / XYZ-Web-Pick):", sysCard));
        m_pathBadge = new QLabel("CHECKING", sysCard);
        pathRow->addWidget(m_pathBadge);
        pathRow->addStretch();
        m_pathToggleBtn = new QPushButton("Inject into PATH", sysCard);
        m_pathToggleBtn->setObjectName("MiniBtn");
        connect(m_pathToggleBtn, &QPushButton::clicked, this, [this]() {
            QString rootDir = XyzConfig::getRootFolderPath();
            bool currentlyIn = XyzWin::isDirInUserPath(rootDir);
            if (XyzWin::setDirInUserPath(rootDir, !currentlyIn)) {
                log(currentlyIn ? "Removed from User PATH." : "Injected into User PATH: " + rootDir);
                refreshSystemStatuses();
            }
        });
        pathRow->addWidget(m_pathToggleBtn);
        sLay->addLayout(pathRow);

        // Row 3: Windows Startup (--tray)
        auto* bootRow = new QHBoxLayout();
        bootRow->addWidget(new QLabel("Silent Tray Autostart on Windows Boot:", sysCard));
        m_bootBadge = new QLabel("CHECKING", sysCard);
        bootRow->addWidget(m_bootBadge);
        bootRow->addStretch();
        m_bootToggleBtn = new QPushButton("Toggle Autostart", sysCard);
        m_bootToggleBtn->setObjectName("MiniBtn");
        connect(m_bootToggleBtn, &QPushButton::clicked, this, [this]() {
            bool on = XyzWin::isAutostartEnabled();
            XyzWin::setAutostartEnabled(XyzConfig::getRootLauncherPath(), !on);
            log(on ? "Disabled Windows startup." : "Enabled silent --tray Windows startup.");
            refreshSystemStatuses();
        });
        bootRow->addWidget(m_bootToggleBtn);
        sLay->addLayout(bootRow);

        lay->addWidget(sysCard);

        // Card B: Behavior & Clipboard Hotkey
        auto* behCard = new QFrame(host);
        behCard->setObjectName("InnerPanel");
        auto* bLay = new QVBoxLayout(behCard);
        bLay->setContentsMargins(14, 12, 14, 12);
        bLay->setSpacing(8);

        auto* behHdr = new QLabel("BEHAVIOR & CLIPBOARD HOTKEY", behCard);
        behHdr->setObjectName("Header");
        bLay->addWidget(behHdr);

        auto* posRow = new QHBoxLayout();
        posRow->addWidget(new QLabel("Picker Popup Position:", behCard));
        m_posCombo = new QComboBox(behCard);
        m_posCombo->addItem("Follow Mouse Cursor", 0);
        m_posCombo->addItem("Screen Center", 1);
        connect(m_posCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
            m_cfg.popupPosition = idx;
            XyzConfig::save(m_cfg);
        });
        posRow->addWidget(m_posCombo);
        posRow->addStretch();
        bLay->addLayout(posRow);

        m_focusCloseCheck = new QCheckBox("Auto-close picker when clicking outside", behCard);
        connect(m_focusCloseCheck, &QCheckBox::toggled, this, [this](bool on) {
            m_cfg.autoCloseOnFocusLost = on;
            XyzConfig::save(m_cfg);
        });
        bLay->addWidget(m_focusCloseCheck);

        m_autoCleanCheck = new QCheckBox("Automatically strip tracking parameters (utm_*, fbclid, gclid) locally", behCard);
        connect(m_autoCleanCheck, &QCheckBox::toggled, this, [this](bool on) {
            m_cfg.autoCleanUrls = on;
            XyzConfig::save(m_cfg);
        });
        bLay->addWidget(m_autoCleanCheck);

        auto* hkRow = new QHBoxLayout();
        m_hkEnableCheck = new QCheckBox("Global Clipboard Link Picker Hotkey:", behCard);
        connect(m_hkEnableCheck, &QCheckBox::toggled, this, [this](bool on) {
            m_cfg.clipboardHotkeyEnabled = on;
            g_hotkeyEnabled.store(on, std::memory_order_relaxed);
            XyzConfig::save(m_cfg);
            log(on ? "Global clipboard hotkey ENABLED." : "Global clipboard hotkey DISABLED.");
        });
        hkRow->addWidget(m_hkEnableCheck);

        m_hkBadge = new QLabel("Alt+Shift+L", behCard);
        m_hkBadge->setObjectName("KeyBadge");
        hkRow->addWidget(m_hkBadge);
        hkRow->addStretch();

        auto* hkPresetCombo = new QComboBox(behCard);
        hkPresetCombo->addItem("Alt+Shift+L");
        hkPresetCombo->addItem("Ctrl+Shift+L");
        hkPresetCombo->addItem("Alt+Shift+U");
        hkPresetCombo->addItem("Ctrl+Alt+V");
        connect(hkPresetCombo, &QComboBox::currentTextChanged, this, [this](const QString& txt) {
            if (txt == "Alt+Shift+L") { m_cfg.clipboardHotkeyMod = MOD_ALT | MOD_SHIFT; m_cfg.clipboardHotkeyVk = 'L'; }
            else if (txt == "Ctrl+Shift+L") { m_cfg.clipboardHotkeyMod = MOD_CONTROL | MOD_SHIFT; m_cfg.clipboardHotkeyVk = 'L'; }
            else if (txt == "Alt+Shift+U") { m_cfg.clipboardHotkeyMod = MOD_ALT | MOD_SHIFT; m_cfg.clipboardHotkeyVk = 'U'; }
            else if (txt == "Ctrl+Alt+V") { m_cfg.clipboardHotkeyMod = MOD_CONTROL | MOD_ALT; m_cfg.clipboardHotkeyVk = 'V'; }
            g_hotkeyMod.store(m_cfg.clipboardHotkeyMod, std::memory_order_relaxed);
            g_hotkeyVk.store(m_cfg.clipboardHotkeyVk, std::memory_order_relaxed);
            m_hkBadge->setText(XyzConfig::formatHotkeyLabel(m_cfg.clipboardHotkeyMod, m_cfg.clipboardHotkeyVk));
            XyzConfig::save(m_cfg);
            log("Updated clipboard hotkey to " + m_hkBadge->text());
        });
        hkRow->addWidget(hkPresetCombo);
        bLay->addLayout(hkRow);

        lay->addWidget(behCard);

        // Card C: XYZ Anime Dark Glass Theme (Chameleon + 10 Glickko Seeds)
        auto* themeCard = new QFrame(host);
        themeCard->setObjectName("InnerPanel");
        auto* thLay = new QVBoxLayout(themeCard);
        thLay->setContentsMargins(14, 12, 14, 12);
        thLay->setSpacing(8);

        auto* thHdr = new QLabel("XYZ DARK GLASS THEME (4-ZONE DEEPGLOW SAFE)", themeCard);
        thHdr->setObjectName("Header");
        thLay->addWidget(thHdr);

        auto* thRow = new QHBoxLayout();
        thRow->addWidget(new QLabel("Palette Seed:", themeCard));
        m_themeCombo = new QComboBox(themeCard);
        m_themeCombo->addItem("AUTO (BG Chameleon)", 0);
        const char* seedNames[10] = {
            "1. Crimson Velvet", "2. Midnight Navy", "3. Deep Jade", "4. Obsidian Violet",
            "5. Rust Ember", "6. Abyssal Teal", "7. Wine Mulberry", "8. Forest Moss",
            "9. Dark Bronze", "10. Storm Indigo"
        };
        for (int i = 0; i < 10; ++i) m_themeCombo->addItem(seedNames[i], i + 1);
        connect(m_themeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
            m_cfg.themeMode = idx;
            XyzConfig::save(m_cfg);
            emit themeChanged();
        });
        thRow->addWidget(m_themeCombo, 1);

        auto* bgBtn = new QPushButton("Change Wallpaper", themeCard);
        bgBtn->setObjectName("ActionBtn");
        connect(bgBtn, &QPushButton::clicked, this, [this]() {
            QString imgPath = QFileDialog::getOpenFileName(this, "Select Glass Background", "", "Images (*.png *.jpg *.jpeg *.webp)");
            if (imgPath.isEmpty()) return;
            QString dest = XyzConfig::getPortableDir("App") + "background.png";
            QImage loaded(imgPath);
            if (!loaded.isNull() && loaded.save(dest, "PNG")) {
                log("Updated App/background.png and recalculated Chameleon palette.");
                emit themeChanged();
            }
        });
        thRow->addWidget(bgBtn);
        thLay->addLayout(thRow);

        lay->addWidget(themeCard);
        lay->addStretch();

        scroll->setWidget(host);
        return scroll;
    }

    void refreshSystemStatuses() {
        bool reg = XyzWin::isRegisteredAsWindowsBrowser();
        bool def = XyzWin::isDefaultHttpHandler();
        m_regBadge->setText(def ? "DEFAULT ACTIVE" : (reg ? "REGISTERED" : "NOT REGISTERED"));
        m_regBadge->setObjectName(reg ? "StatusOn" : "StatusOff");
        m_regBadge->style()->unpolish(m_regBadge);
        m_regBadge->style()->polish(m_regBadge);

        bool inPath = XyzWin::isDirInUserPath(XyzConfig::getRootFolderPath());
        m_pathBadge->setText(inPath ? "IN PATH" : "NOT IN PATH");
        m_pathBadge->setObjectName(inPath ? "StatusOn" : "StatusOff");
        m_pathBadge->style()->unpolish(m_pathBadge);
        m_pathBadge->style()->polish(m_pathBadge);
        m_pathToggleBtn->setText(inPath ? "Remove from PATH" : "Inject into PATH");

        bool boot = XyzWin::isAutostartEnabled();
        m_bootBadge->setText(boot ? "AUTOSTART ON" : "AUTOSTART OFF");
        m_bootBadge->setObjectName(boot ? "StatusOn" : "StatusOff");
        m_bootBadge->style()->unpolish(m_bootBadge);
        m_bootBadge->style()->polish(m_bootBadge);
        m_bootToggleBtn->setText(boot ? "Disable Autostart" : "Enable Autostart");

        m_posCombo->blockSignals(true);
        m_posCombo->setCurrentIndex(m_cfg.popupPosition);
        m_posCombo->blockSignals(false);

        m_focusCloseCheck->blockSignals(true);
        m_focusCloseCheck->setChecked(m_cfg.autoCloseOnFocusLost);
        m_focusCloseCheck->blockSignals(false);

        m_autoCleanCheck->blockSignals(true);
        m_autoCleanCheck->setChecked(m_cfg.autoCleanUrls);
        m_autoCleanCheck->blockSignals(false);

        m_hkEnableCheck->blockSignals(true);
        m_hkEnableCheck->setChecked(m_cfg.clipboardHotkeyEnabled);
        m_hkEnableCheck->blockSignals(false);

        m_hkBadge->setText(XyzConfig::formatHotkeyLabel(m_cfg.clipboardHotkeyMod, m_cfg.clipboardHotkeyVk));

        m_themeCombo->blockSignals(true);
        m_themeCombo->setCurrentIndex(qBound(0, m_cfg.themeMode, 10));
        m_themeCombo->blockSignals(false);
    }

    void saveAndNotify(const QString& msg) {
        XyzConfig::save(m_cfg);
        refreshAll();
        log(msg);
        emit configChanged();
    }

    AppConfig& m_cfg;
    XyzTokens m_tokens;
    QString m_bgPath;
    XyzGlassPanel* m_panel = nullptr;
    QLabel* m_seedPill = nullptr;
    QPushButton* m_tabApps = nullptr;
    QPushButton* m_tabRules = nullptr;
    QPushButton* m_tabSystem = nullptr;
    QStackedWidget* m_stack = nullptr;
    QTextEdit* m_logBox = nullptr;

    QWidget* m_appsHost = nullptr;
    QVBoxLayout* m_appsLayout = nullptr;

    QCheckBox* m_rulesEnableCheck = nullptr;
    QComboBox* m_ruleTypeCombo = nullptr;
    QLineEdit* m_rulePatternEdit = nullptr;
    QComboBox* m_ruleAppCombo = nullptr;
    QWidget* m_rulesHost = nullptr;
    QVBoxLayout* m_rulesLayout = nullptr;

    QLabel* m_regBadge = nullptr;
    QLabel* m_pathBadge = nullptr;
    QLabel* m_bootBadge = nullptr;
    QPushButton* m_pathToggleBtn = nullptr;
    QPushButton* m_bootToggleBtn = nullptr;
    QComboBox* m_posCombo = nullptr;
    QCheckBox* m_focusCloseCheck = nullptr;
    QCheckBox* m_autoCleanCheck = nullptr;
    QCheckBox* m_hkEnableCheck = nullptr;
    QLabel* m_hkBadge = nullptr;
    QComboBox* m_themeCombo = nullptr;
};

// ============================================================================
// Core Controller: Warm Named Pipe IPC + Tray + Hotkey + Routing
// ============================================================================
class WebPickController : public QObject {
    Q_OBJECT
public:
    explicit WebPickController(QObject* parent = nullptr) : QObject(parent) {
        g_controller = this;
        loadOrBootstrapConfig();
        reloadThemeTokens();

        // Sync global keyboard hook atomics
        g_hotkeyEnabled.store(m_cfg.clipboardHotkeyEnabled, std::memory_order_relaxed);
        g_hotkeyMod.store(m_cfg.clipboardHotkeyMod, std::memory_order_relaxed);
        g_hotkeyVk.store(m_cfg.clipboardHotkeyVk, std::memory_order_relaxed);

        m_picker = new PickerPopup(m_cfg, m_tokens, m_bgPath);
        m_manager = new ManageWindow(m_cfg, m_tokens, m_bgPath);

        QString iconPath = XyzChameleon::findAsset("icon.ico");
        if (!iconPath.isEmpty()) {
            QIcon appIcon(iconPath);
            qApp->setWindowIcon(appIcon);
            m_picker->setWindowIcon(appIcon);
            m_manager->setWindowIcon(appIcon);
        }

        connect(m_picker, &PickerPopup::appChosen, this, &WebPickController::onAppChosen);
        connect(m_picker, &PickerPopup::urlCopied, this, [this](const QString& url) {
            m_manager->log("Copied URL to clipboard: " + url);
            XyzGhostToast::showToast(m_tokens, "Link Copied", url.left(64));
        });
        connect(m_picker, &PickerPopup::requestManage, this, &WebPickController::showManager);
        connect(m_picker, &PickerPopup::requestQuickAddApp, this, &WebPickController::onQuickAddApp);

        connect(m_manager, &ManageWindow::configChanged, this, [this]() {
            m_picker->rebuildCards();
        });
        connect(m_manager, &ManageWindow::themeChanged, this, &WebPickController::onThemeChanged);
        connect(m_manager, &ManageWindow::requestPickClipboard, this, &WebPickController::onClipboardHotkeyTriggered);
        connect(m_manager, &ManageWindow::requestTestPicker, this, [this](const QString& url) {
            m_picker->showForUrl(url);
        });

        setupTray(iconPath);
        startPipeServer();

        m_manager->log(QString("XYZ Web Pick v1.0 warm daemon ready (%1 apps, %2 rules).")
                           .arg(m_cfg.apps.size())
                           .arg(m_cfg.rules.size()));
    }

    ~WebPickController() override {
        stopPipeServer();
        g_controller = nullptr;
        delete m_picker;
        delete m_manager;
    }

public slots:
    void handleCommand(const QString& cmd) {
        if (cmd.startsWith("URL:")) {
            handleIncomingUrl(cmd.mid(4));
        } else if (cmd == "CLIP:") {
            onClipboardHotkeyTriggered();
        } else if (cmd == "MANAGE:") {
            showManager();
        } else if (cmd == "OPEN:") {
            // If clipboard contains a URL, open picker directly with it; otherwise open manager
            QString clipUrl = XyzConfig::extractUrlFromText(XyzWin::getSysClipboardText());
            if (!clipUrl.isEmpty()) {
                m_manager->log("Opened with clipboard URL: " + clipUrl);
                m_picker->showForUrl(clipUrl);
            } else {
                showManager();
            }
        } else if (cmd == "EXIT:") {
            qApp->quit();
        }
    }

    void handleIncomingUrl(const QString& rawUrl) {
        QString url = rawUrl.trimmed();
        if (url.isEmpty()) {
            showManager();
            return;
        }
        if (m_cfg.autoCleanUrls) {
            url = XyzConfig::cleanUrlLocal(url);
        }

        // Hold Shift to bypass domain rules and always force picker
        bool shiftHeld = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        if (!shiftHeld) {
            QString matchedAppId = XyzConfig::matchRule(m_cfg, url);
            if (!matchedAppId.isEmpty()) {
                m_manager->log("Auto-routed by rule -> " + url);
                onAppChosen(matchedAppId, url, false, false);
                return;
            }
        }

        m_manager->log("Picker triggered: " + url);
        m_picker->showForUrl(url);
    }

    void onClipboardHotkeyTriggered() {
        QString raw = XyzWin::getSysClipboardText();
        QString url = XyzConfig::extractUrlFromText(raw);
        if (url.isEmpty()) {
            m_manager->log("Clipboard picker opened (no URL detected in clipboard).");
            m_picker->showForUrl(raw.trimmed());
            return;
        }
        m_manager->log("Clipboard URL captured: " + url);
        m_picker->showForUrl(url);
    }

    void showManager() {
        m_manager->refreshAll();
        m_manager->showNormal();
        m_manager->raise();
        m_manager->activateWindow();
    }

private slots:
    void onAppChosen(const QString& appId, const QString& url, bool privateMode, bool rememberDomain) {
        for (auto& app : m_cfg.apps) {
            if (app.id == appId) {
                QString err;
                if (XyzWin::launchAppWithUrl(app, url, privateMode, &err)) {
                    app.usage += 1;
                    if (rememberDomain) {
                        QString host = XyzConfig::extractDisplayHost(url);
                        if (!host.isEmpty()) {
                            DomainRule r;
                            r.type = "domain";
                            r.pattern = host;
                            r.appId = app.id;
                            r.enabled = true;
                            m_cfg.rules.append(r);
                            m_manager->log("Saved domain rule: " + host + " -> " + app.name);
                        }
                    }
                    XyzConfig::save(m_cfg);
                    m_manager->refreshAll();
                    m_manager->log(QString("Launched %1%2").arg(app.name, privateMode ? " [Private]" : ""));
                } else {
                    m_manager->log("ERROR launching " + app.name + ": " + err);
                    XyzGhostToast::showToast(m_tokens, "Launch Failed", err);
                }
                return;
            }
        }
    }

    void onQuickAddApp() {
        m_picker->setSuspendFocusClose(true);
        AddEditAppDialog dlg(m_tokens, m_bgPath, nullptr, m_picker);
        if (dlg.exec() == QDialog::Accepted) {
            AppEntry added = dlg.result();
            m_cfg.apps.append(added);
            XyzConfig::save(m_cfg);
            m_picker->rebuildCards();
            m_manager->refreshAll();
            m_manager->log("Quick-added app: " + added.name);
        }
        m_picker->setSuspendFocusClose(false);
        m_picker->raise();
        m_picker->activateWindow();
    }

    void onThemeChanged() {
        reloadThemeTokens();
        m_picker->applyTheme(m_tokens, m_bgPath);
        m_manager->applyTheme(m_tokens, m_bgPath);
    }

private:
    void loadOrBootstrapConfig() {
        if (XyzConfig::load(m_cfg)) return;

        // First run: migrate user's legacy BrowserPicker apps/rules cleanly + scan installed browsers
        XyzWin::importLegacyBrowserPicker(m_cfg);
        auto scanned = XyzWin::scanInstalledBrowsers(m_cfg.apps);
        for (const auto& a : scanned) m_cfg.apps.append(a);

        // Also detect Tor Browser portable if present
        QString torExe = "D:\\Extras\\Portable\\Tor Browser\\Browser\\firefox.exe";
        if (QFileInfo::exists(torExe)) {
            bool already = false;
            for (const auto& a : m_cfg.apps) {
                if (QDir::cleanPath(a.exePath).compare(QDir::cleanPath(torExe), Qt::CaseInsensitive) == 0) {
                    already = true;
                    break;
                }
            }
            if (!already) {
                AppEntry tor;
                tor.id = XyzConfig::makeId("Tor Browser");
                tor.name = "Tor Browser";
                tor.exePath = torExe;
                tor.argsTemplate = "{url}";
                tor.enabled = true;
                m_cfg.apps.append(tor);
            }
        }

        XyzConfig::save(m_cfg);
    }

    void reloadThemeTokens() {
        m_bgPath = XyzChameleon::findAsset("background.png");
        if (m_cfg.themeMode >= 1 && m_cfg.themeMode <= 10) {
            m_tokens = XyzChameleon::fromGlickkoSeed(m_cfg.themeMode);
        } else if (!m_bgPath.isEmpty()) {
            m_tokens = XyzChameleon::fromImage(QImage(m_bgPath));
        } else {
            m_tokens = XyzChameleon::fromGlickkoSeed(2);
        }
    }

    void setupTray(const QString& iconPath) {
        m_tray = new QSystemTrayIcon(this);
        if (!iconPath.isEmpty()) {
            m_tray->setIcon(QIcon(iconPath));
        } else {
            m_tray->setIcon(qApp->style()->standardIcon(QStyle::SP_ComputerIcon));
        }
        m_tray->setToolTip("XYZ Web Pick - Instant Link Router");

        auto* menu = new QMenu();
        auto* actClip = menu->addAction("Pick Link from Clipboard (Alt+Shift+L)");
        connect(actClip, &QAction::triggered, this, &WebPickController::onClipboardHotkeyTriggered);

        auto* actOpen = menu->addAction("Open Link Picker...");
        connect(actOpen, &QAction::triggered, this, [this]() { m_picker->showForUrl(""); });

        menu->addSeparator();

        auto* actManage = menu->addAction("Manage Apps && Rules");
        connect(actManage, &QAction::triggered, this, &WebPickController::showManager);

        auto* actDef = menu->addAction("Open Windows Default Apps");
        connect(actDef, &QAction::triggered, this, []() { XyzWin::openWindowsDefaultApps(); });

        menu->addSeparator();

        auto* actQuit = menu->addAction("Exit XYZ Web Pick");
        connect(actQuit, &QAction::triggered, qApp, &QCoreApplication::quit);

        m_tray->setContextMenu(menu);
        connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
            if (reason == QSystemTrayIcon::DoubleClick) {
                showManager();
            } else if (reason == QSystemTrayIcon::Trigger) {
                onClipboardHotkeyTriggered();
            }
        });
        m_tray->show();
    }

    void startPipeServer() {
        m_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        m_pipeRunning.store(true);
        m_pipeThread = std::thread([this]() {
            while (m_pipeRunning.load()) {
                HANDLE hPipe = CreateNamedPipeW(
                    kPipeName,
                    PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED,
                    PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
                    PIPE_UNLIMITED_INSTANCES,
                    0,
                    8192,
                    0,
                    nullptr
                );
                if (hPipe == INVALID_HANDLE_VALUE) {
                    Sleep(100);
                    continue;
                }

                OVERLAPPED ov = {};
                ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
                BOOL connected = ConnectNamedPipe(hPipe, &ov);
                if (!connected) {
                    DWORD err = GetLastError();
                    if (err == ERROR_IO_PENDING) {
                        HANDLE handles[2] = { ov.hEvent, m_stopEvent };
                        DWORD wait = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
                        if (wait == WAIT_OBJECT_0 + 1) {
                            CancelIo(hPipe);
                            CloseHandle(ov.hEvent);
                            CloseHandle(hPipe);
                            break;
                        }
                    } else if (err != ERROR_PIPE_CONNECTED) {
                        CloseHandle(ov.hEvent);
                        CloseHandle(hPipe);
                        continue;
                    }
                }
                CloseHandle(ov.hEvent);

                std::string buf;
                char chunk[1024];
                HANDLE readEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
                while (m_pipeRunning.load()) {
                    ResetEvent(readEvent);
                    OVERLAPPED rov = {};
                    rov.hEvent = readEvent;
                    DWORD bytesRead = 0;
                    BOOL ok = ReadFile(hPipe, chunk, sizeof(chunk), &bytesRead, &rov);
                    if (!ok) {
                        DWORD err = GetLastError();
                        if (err == ERROR_IO_PENDING) {
                            HANDLE rHandles[2] = { readEvent, m_stopEvent };
                            DWORD rw = WaitForMultipleObjects(2, rHandles, FALSE, 1500);
                            if (rw != WAIT_OBJECT_0) {
                                CancelIo(hPipe);
                                break;
                            }
                            if (!GetOverlappedResult(hPipe, &rov, &bytesRead, FALSE)) {
                                break;
                            }
                        } else {
                            break; // ERROR_BROKEN_PIPE (client closed cleanly) or error
                        }
                    }
                    if (bytesRead == 0) break;
                    buf.append(chunk, bytesRead);
                    if (buf.size() > 65536) break;
                }
                CloseHandle(readEvent);
                DisconnectNamedPipe(hPipe);
                CloseHandle(hPipe);

                if (!buf.empty()) {
                    QString qCmd = QString::fromUtf8(buf.data(), static_cast<int>(buf.size()));
                    QMetaObject::invokeMethod(this, "handleCommand", Qt::QueuedConnection, Q_ARG(QString, qCmd));
                }
            }
        });
    }

    void stopPipeServer() {
        m_pipeRunning.store(false);
        if (m_stopEvent) SetEvent(m_stopEvent);
        if (m_pipeThread.joinable()) m_pipeThread.join();
        if (m_stopEvent) {
            CloseHandle(m_stopEvent);
            m_stopEvent = nullptr;
        }
    }

    AppConfig m_cfg;
    XyzTokens m_tokens;
    QString m_bgPath;
    PickerPopup* m_picker = nullptr;
    ManageWindow* m_manager = nullptr;
    QSystemTrayIcon* m_tray = nullptr;
    std::atomic<bool> m_pipeRunning{false};
    HANDLE m_stopEvent = nullptr;
    std::thread m_pipeThread;
};

int main(int argc, char* argv[]) {
    // 1. Single-instance guard
    HANDLE hMutex = CreateMutexA(nullptr, FALSE, kMutexName);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    // 2. Explicit AppUserModelID for Windows taskbar identity & grouping
    SetCurrentProcessExplicitAppUserModelID(L"XYZ.WebPick.Production.v1");

    // 3. DLL search order hardening
    using SetDefaultDllDirsFn = BOOL(WINAPI*)(DWORD);
    auto pSetDDD = reinterpret_cast<SetDefaultDllDirsFn>(
        GetProcAddress(GetModuleHandleW(L"kernel32"), "SetDefaultDllDirectories"));
    if (pSetDDD) {
        pSetDDD(LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    }

    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);

    // Install low-level keyboard hook for global clipboard link picker
    g_kbdHook = SetWindowsHookExW(WH_KEYBOARD_LL, LowLevelKeyboardProc, GetModuleHandleW(nullptr), 0);

    WebPickController controller;

    // Parse initial CLI command
    const QStringList args = QCoreApplication::arguments();
    bool trayMode = false;
    bool clipMode = false;
    bool manageMode = false;
    QString initialUrl;
    for (int i = 1; i < args.size(); ++i) {
        const QString& a = args[i];
        if (a.compare("--tray", Qt::CaseInsensitive) == 0 || a.compare("-tray", Qt::CaseInsensitive) == 0) {
            trayMode = true;
        } else if (a.compare("--clip", Qt::CaseInsensitive) == 0 || a.compare("-c", Qt::CaseInsensitive) == 0) {
            clipMode = true;
        } else if (a.compare("--manage", Qt::CaseInsensitive) == 0 || a.compare("-m", Qt::CaseInsensitive) == 0) {
            manageMode = true;
        } else if (initialUrl.isEmpty()) {
            initialUrl = a;
        }
    }

    QTimer::singleShot(0, &controller, [&]() {
        if (!initialUrl.isEmpty()) {
            controller.handleIncomingUrl(initialUrl);
        } else if (clipMode) {
            controller.onClipboardHotkeyTriggered();
        } else if (manageMode) {
            controller.showManager();
        } else if (!trayMode) {
            controller.showManager();
        }
    });

    int exitCode = app.exec();

    if (g_kbdHook) {
        UnhookWindowsHookEx(g_kbdHook);
        g_kbdHook = nullptr;
    }
    if (hMutex) CloseHandle(hMutex);
    return exitCode;
}

#include "main.moc"
