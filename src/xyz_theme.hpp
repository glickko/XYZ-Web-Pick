#pragma once
// XYZ-UIUX v4.0 C++20 / Qt6 Runtime Chameleon & DeepGlow Glass Engine
// Drop App/background.png beside the app (or inside _internal/App/) — theme auto-adapts on startup.

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QGraphicsDropShadowEffect>
#include <QGuiApplication>
#include <QImage>
#include <QLabel>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QScreen>
#include <QString>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QWindow>
#include <array>
#include <cmath>

struct XyzTokens {
    QString seedName;
    double h1Deg = 224.0;
    double h2Deg = 268.0;
    QColor bgAbyss{11, 12, 16};
    QColor glassVeil{13, 14, 19};
    QColor cardGlass{18, 20, 27};
    QColor inputWell{9, 10, 14};
    QColor seedCore{28, 52, 117};
    QColor seedCoreHover{36, 64, 138};
    QColor seedCorePress{22, 42, 96};
    QColor rimEmissive{136, 168, 255};
    QColor rimSecondary{178, 138, 255};
    QColor textPrimary{230, 236, 245};
    QColor textSecondary{174, 184, 204};
    QColor textMuted{125, 135, 156};
    QColor semOnCore{18, 68, 46};
    QColor semOnRim{74, 222, 149};
    QColor semWarnCore{82, 52, 16};
    QColor semWarnRim{255, 184, 77};
    QColor semErrCore{88, 22, 34};
    QColor semErrRim{255, 107, 129};
};

class XyzChameleon {
public:
    static double lum601(const QColor& c) {
        return 0.299 * c.redF() * 255.0 + 0.587 * c.greenF() * 255.0 + 0.114 * c.blueF() * 255.0;
    }

    static QColor solveRgbAtLuminance(double hDeg, double sTarget, double lTarget) {
        double h = std::fmod(std::fmod(hDeg, 360.0) + 360.0, 360.0) / 360.0;
        QColor top = QColor::fromHsvF(h, std::clamp(sTarget, 0.0, 1.0), 1.0);
        if (lum601(top) >= lTarget) {
            double lo = 0.0, hi = 1.0;
            for (int i = 0; i < 28; ++i) {
                double mid = 0.5 * (lo + hi);
                QColor c = QColor::fromHsvF(h, sTarget, mid);
                if (lum601(c) < lTarget) lo = mid; else hi = mid;
            }
            return QColor::fromHsvF(h, sTarget, 0.5 * (lo + hi));
        }
        double lo = 0.0, hi = sTarget;
        for (int i = 0; i < 28; ++i) {
            double mid = 0.5 * (lo + hi);
            QColor c = QColor::fromHsvF(h, mid, 1.0);
            if (lum601(c) > lTarget) lo = mid; else hi = mid;
        }
        return QColor::fromHsvF(h, 0.5 * (lo + hi), 1.0);
    }

    static XyzTokens fromGlickkoSeed(int index1Based) {
        struct SeedDef { const char* name; int r, g, b; };
        static constexpr SeedDef SEEDS[10] = {
            {"Crimson Velvet",  96, 20, 38},
            {"Midnight Navy",   20, 48, 102},
            {"Deep Jade",       18, 72, 54},
            {"Obsidian Violet", 68, 28, 90},
            {"Rust Ember",      98, 42, 22},
            {"Abyssal Teal",    18, 64, 82},
            {"Wine Mulberry",   82, 24, 58},
            {"Forest Moss",     28, 68, 34},
            {"Dark Bronze",     84, 54, 18},
            {"Storm Indigo",    38, 50, 86},
        };
        int idx = std::clamp(index1Based - 1, 0, 9);
        const SeedDef& s = SEEDS[idx];
        QColor core(s.r, s.g, s.b);
        double h1 = core.hsvHueF() >= 0 ? core.hsvHueF() * 360.0 : 224.0;
        double h2 = std::fmod(h1 + 38.0, 360.0);
        XyzTokens tok = fromHues(h1, h2, QString::fromLatin1(s.name));
        tok.seedCore = core;
        return tok;
    }

    static XyzTokens fromHues(double h1, double h2, const QString& label = "Auto Chameleon") {
        XyzTokens t;
        t.seedName = label;
        t.h1Deg = h1;
        t.h2Deg = h2;
        t.bgAbyss = solveRgbAtLuminance(h1, 0.36, 12.0);
        t.glassVeil = solveRgbAtLuminance(h1, 0.34, 14.0);
        t.cardGlass = solveRgbAtLuminance(h1, 0.28, 19.0);
        t.inputWell = solveRgbAtLuminance(h1, 0.36, 10.0);
        t.seedCore = solveRgbAtLuminance(h1, 0.76, 52.0);
        t.seedCoreHover = solveRgbAtLuminance(h1, 0.78, 63.0);
        t.seedCorePress = solveRgbAtLuminance(h1, 0.74, 42.0);
        t.rimEmissive = solveRgbAtLuminance(h1, 0.86, 168.0);
        t.rimSecondary = solveRgbAtLuminance(h2, 0.84, 158.0);
        return t;
    }

    static XyzTokens fromImage(const QImage& img) {
        if (img.isNull()) return fromGlickkoSeed(2);
        QImage small = img.convertToFormat(QImage::Format_RGB32).scaled(96, 96, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        std::array<double, 36> bins{}, hSin{}, hCos{};
        constexpr double PI = 3.14159265358979323846;
        for (int y = 0; y < small.height(); ++y) {
            for (int x = 0; x < small.width(); ++x) {
                QColor c = small.pixelColor(x, y);
                double deg = c.hsvHueF() * 360.0;
                double s = c.hsvSaturationF();
                double v = c.valueF();
                if (deg < 0.0 || v < 0.16 || s < 0.16) continue;
                if (v > 0.92 && s < 0.25) continue;
                double cv = std::clamp(v, 0.15, 0.95);
                double wt = std::pow(s, 1.6) * (0.35 + 0.65 * std::sin(PI * cv));
                if (deg >= 12.0 && deg <= 44.0 && s < 0.55 && v > 0.50) wt *= 0.10;
                int bi = static_cast<int>(deg / 10.0) % 36;
                bins[bi] += wt;
                double rad = deg * PI / 180.0;
                hSin[bi] += wt * std::sin(rad);
                hCos[bi] += wt * std::cos(rad);
            }
        }
        std::array<double, 36> sm{};
        for (int i = 0; i < 36; ++i) {
            sm[i] = 0.25 * bins[(i + 35) % 36] + 0.5 * bins[i] + 0.25 * bins[(i + 1) % 36];
        }
        int b1 = 0;
        for (int i = 1; i < 36; ++i) if (sm[i] > sm[b1]) b1 = i;
        if (sm[b1] <= 1e-6) return fromHues(224.0, 268.0, "Default Astral");
        double sx = 0.0, sy = 0.0;
        for (int d : {-1, 0, 1}) {
            int idx = (b1 + d + 36) % 36;
            sx += hCos[idx]; sy += hSin[idx];
        }
        double h1 = std::fmod(std::atan2(sy, sx) * 180.0 / PI + 360.0, 360.0);
        int b2 = -1;
        double best2 = -1.0;
        for (int i = 0; i < 36; ++i) {
            int dist = std::min((i - b1 + 36) % 36, (b1 - i + 36) % 36);
            if (dist >= 4 && sm[i] > best2) { best2 = sm[i]; b2 = i; }
        }
        double h2 = std::fmod(h1 + 38.0, 360.0);
        if (b2 >= 0 && sm[b2] >= 0.12 * sm[b1]) {
            double sx2 = 0.0, sy2 = 0.0;
            for (int d : {-1, 0, 1}) {
                int idx = (b2 + d + 36) % 36;
                sx2 += hCos[idx]; sy2 += hSin[idx];
            }
            h2 = std::fmod(std::atan2(sy2, sx2) * 180.0 / PI + 360.0, 360.0);
        }
        return fromHues(h1, h2, "Auto Chameleon");
    }

    static QString qrgba(const QColor& c, int a) {
        return QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(a);
    }

    static QString buildStyleSheet(const XyzTokens& t) {
        return QString(R"(
            * { font-family: 'Segoe UI Variable', 'Segoe UI', sans-serif; outline: none; }
            QWidget { color: %1; }
            QLabel { color: %2; font-size: 9pt; background: transparent; }
            QLabel#AppTitle { color: %3; font-size: 13pt; font-weight: 800; letter-spacing: 0.8px; }
            QLabel#Header { color: %3; font-size: 8.5pt; font-weight: 700; letter-spacing: 1px; margin-top: 4px; }
            QLabel#Subtext { color: %4; font-size: 8pt; }
            QLabel#VersionTag { color: %3; background-color: %5; border: 1px solid %6; border-radius: 4px; padding: 1px 6px; font-size: 7.5pt; font-weight: 700; }
            QLabel#KeyBadge { background-color: %7; color: %3; border: 1px solid %6; border-radius: 4px; padding: 2px 7px; font-family: 'Consolas', monospace; font-size: 8pt; font-weight: 700; }
            QPushButton { background-color: %8; color: %1; font-weight: 700; font-size: 9pt; border: 1px solid %6; border-radius: 6px; padding: 6px 14px; min-height: 26px; }
            QPushButton:hover { background-color: qradialgradient(cx:0.5, cy:0.5, radius:0.85, fx:0.5, fy:0.5, stop:0 %9, stop:1 %10); border: 1px solid %3; color: #FFFFFF; }
            QPushButton:pressed { background-color: %11; }
            QPushButton#ActionBtn { background-color: %12; color: %2; border: 1px solid rgba(255,255,255,26); }
            QPushButton#ActionBtn:hover { border: 1px solid %3; color: %1; }
            QPushButton#LiveBtnOn { background-color: %13; color: %14; border: 1px solid %14; }
            QPushButton#LiveBtnOff { background-color: %15; color: %16; border: 1px solid %16; }
            QPushButton#TitleBtn { background: transparent; border: none; color: %2; font-weight: 700; min-height: 22px; padding: 2px 8px; border-radius: 4px; }
            QPushButton#TitleBtn:hover { background-color: rgba(255,255,255,28); color: %1; }
            QLineEdit, QComboBox, QTextEdit, QKeySequenceEdit, QSpinBox { background-color: %7; color: %1; border: 1px solid %17; border-radius: 6px; padding: 5px 10px; min-height: 24px; }
            QLineEdit:focus, QComboBox:focus, QTextEdit:focus { border: 1px solid %3; }
            QFrame#InnerPanel { background-color: %12; border: 1px solid rgba(255,255,255,24); border-radius: 10px; }
            QFrame#ActiveHUD { background-color: %18; border: 1px solid %17; border-radius: 8px; }
            QScrollArea { background: transparent; border: none; }
        )")
            .arg(t.textPrimary.name())
            .arg(t.textSecondary.name())
            .arg(t.rimEmissive.name())
            .arg(t.textMuted.name())
            .arg(qrgba(t.seedCore, 215))
            .arg(qrgba(t.rimEmissive, 140))
            .arg(qrgba(t.inputWell, 218))
            .arg(t.seedCore.name())
            .arg(qrgba(t.rimEmissive, 72))
            .arg(t.seedCoreHover.name())
            .arg(t.seedCorePress.name())
            .arg(qrgba(t.cardGlass, 165))
            .arg(t.semOnCore.name())
            .arg(t.semOnRim.name())
            .arg(t.semErrCore.name())
            .arg(t.semErrRim.name())
            .arg(qrgba(t.rimEmissive, 82))
            .arg(qrgba(t.seedCore, 72));
    }

    static QString findAsset(const QString& fileName) {
        const QString base = QCoreApplication::applicationDirPath();
        const QStringList candidates = {
            base + "/App/" + fileName,
            base + "/_internal/App/" + fileName,
            base + "/../App/" + fileName,
            QDir::currentPath() + "/App/" + fileName,
        };
        for (const QString& p : candidates) {
            if (QFile::exists(p)) return QDir::cleanPath(p);
        }
        return QString();
    }
};

class XyzGlassPanel : public QWidget {
public:
    explicit XyzGlassPanel(const XyzTokens& tokens, const QString& bgPath = "", QWidget* parent = nullptr)
        : QWidget(parent), m_tokens(tokens) {
        if (!bgPath.isEmpty() && QFile::exists(bgPath)) {
            m_bg.load(bgPath);
        }
    }

    void setTokensAndBg(const XyzTokens& tokens, const QPixmap& bg) {
        m_tokens = tokens;
        m_bg = bg;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);

        QPainterPath clip;
        clip.addRoundedRect(rect(), 14, 14);
        p.setClipPath(clip);

        if (!m_bg.isNull()) {
            QPixmap scaled = m_bg.scaled(size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            QRect crop((scaled.width() - width()) / 2, (scaled.height() - height()) / 2, width(), height());
            p.drawPixmap(rect(), scaled, crop);
            QColor veil = m_tokens.glassVeil;
            veil.setAlpha(216);
            p.fillRect(rect(), veil);
        } else {
            QColor solid = m_tokens.bgAbyss;
            solid.setAlpha(246);
            p.fillRect(rect(), solid);
        }

        // Specular top-edge hairline for After Effects Deep Glow pickup
        QLinearGradient topLine(0, 0, width(), 0);
        QColor r0 = m_tokens.rimEmissive; r0.setAlpha(0);
        QColor r1 = m_tokens.rimEmissive; r1.setAlpha(155);
        QColor r2 = m_tokens.rimSecondary; r2.setAlpha(90);
        topLine.setColorAt(0.0, r0);
        topLine.setColorAt(0.28, r1);
        topLine.setColorAt(0.75, r2);
        topLine.setColorAt(1.0, r0);
        p.setPen(QPen(QBrush(topLine), 1.5));
        p.drawLine(QPointF(16, 1.0), QPointF(width() - 16, 1.0));

        // Subtle perimeter rim border
        QColor border = m_tokens.rimEmissive;
        border.setAlpha(96);
        p.setPen(QPen(border, 1.2));
        p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 14, 14);
    }

    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && window() && window()->windowHandle()) {
            window()->windowHandle()->startSystemMove();
        }
    }

private:
    XyzTokens m_tokens;
    QPixmap m_bg;
};

class XyzGhostToast : public QWidget {
public:
    static void showToast(const XyzTokens& tokens, const QString& title, const QString& detail, int displayMs = 2400) {
        auto* toast = new XyzGhostToast(tokens, title, detail, displayMs);
        toast->show();
    }

private:
    XyzGhostToast(const XyzTokens& t, const QString& title, const QString& detail, int displayMs) {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_ShowWithoutActivating);

        auto* outer = new QVBoxLayout(this);
        outer->setContentsMargins(10, 10, 10, 10);
        auto* card = new QWidget(this);
        card->setStyleSheet(QString("background-color: %1; border: 1px solid %2; border-radius: 8px;")
                                .arg(XyzChameleon::qrgba(t.glassVeil, 240))
                                .arg(t.rimEmissive.name()));
        auto* lay = new QVBoxLayout(card);
        lay->setContentsMargins(14, 10, 14, 10);
        lay->setSpacing(3);
        auto* tLbl = new QLabel(title, card);
        tLbl->setStyleSheet(QString("color: %1; font-weight: 700; font-size: 9pt; border: none; background: transparent;").arg(t.rimEmissive.name()));
        auto* dLbl = new QLabel(detail, card);
        dLbl->setStyleSheet(QString("color: %1; font-size: 8pt; border: none; background: transparent;").arg(t.textSecondary.name()));
        lay->addWidget(tLbl);
        lay->addWidget(dLbl);
        outer->addWidget(card);

        auto* shadow = new QGraphicsDropShadowEffect(card);
        shadow->setBlurRadius(20);
        shadow->setColor(QColor(0, 0, 0, 190));
        shadow->setOffset(0, 6);
        card->setGraphicsEffect(shadow);

        adjustSize();
        if (QScreen* s = QGuiApplication::primaryScreen()) {
            QRect g = s->availableGeometry();
            move(g.left() + 24, g.top() + 24);
        }
        QTimer::singleShot(displayMs, this, &QWidget::close);
    }
};
