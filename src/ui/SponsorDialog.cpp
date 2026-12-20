#include "SponsorDialog.h"
#include "Theme.h"

#include <QCheckBox>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSettings>
#include <QUrl>
#include <QVBoxLayout>

namespace halfstar {

// Small decorative header: the brand gradient with a coffee cup drawn on it
class CoffeeHeader : public QWidget {
public:
    explicit CoffeeHeader(QWidget* p) : QWidget(p) { setFixedHeight(120); }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(rect()), 12, 12);
        p.setClipPath(clip);
        QLinearGradient g = Theme::brandGradient(0, width());
        p.fillRect(rect(), g);
        p.fillRect(rect(), QColor(0, 0, 0, 30));
        // cup
        const QPointF c(width() / 2.0, height() / 2.0 + 6);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#f8f5f0"));
        QPainterPath cup;
        cup.moveTo(c.x() - 26, c.y() - 18);
        cup.lineTo(c.x() + 26, c.y() - 18);
        cup.cubicTo(c.x() + 26, c.y() + 14, c.x() + 14, c.y() + 26, c.x(), c.y() + 26);
        cup.cubicTo(c.x() - 14, c.y() + 26, c.x() - 26, c.y() + 14, c.x() - 26, c.y() - 18);
        p.drawPath(cup);
        p.setPen(QPen(QColor("#f8f5f0"), 6));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(c.x() + 16, c.y() - 12, 22, 22), -70 * 16, 150 * 16);
        // steam
        p.setPen(QPen(QColor(248, 245, 240, 200), 3, Qt::SolidLine, Qt::RoundCap));
        for (int i = -1; i <= 1; ++i) {
            QPainterPath s;
            const qreal x = c.x() + i * 13;
            s.moveTo(x, c.y() - 26);
            s.cubicTo(x - 6, c.y() - 34, x + 6, c.y() - 40, x, c.y() - 48);
            p.drawPath(s);
        }
    }
};

SponsorDialog::SponsorDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Support Halfstar Studio"));
    setFixedWidth(440);
    auto* l = new QVBoxLayout(this);
    l->setContentsMargins(20, 20, 20, 18);
    l->setSpacing(12);
    l->addWidget(new CoffeeHeader(this));

    auto* title = new QLabel(QStringLiteral("Enjoying Halfstar Studio?"), this);
    title->setFont(Theme::displayFont(16));
    title->setAlignment(Qt::AlignCenter);
    l->addWidget(title);
    auto* body = new QLabel(QStringLiteral(
        "Halfstar Studio is free and open source, made by an independent developer. "
        "If it helps you make beats, you can buy me a coffee through GitHub Sponsors: "
        "it keeps new features and updates coming."), this);
    body->setWordWrap(true);
    body->setAlignment(Qt::AlignCenter);
    body->setProperty("dim", true);
    l->addWidget(body);

    auto* sponsor = new QPushButton(QStringLiteral("Buy me a coffee"), this);
    sponsor->setProperty("primary", true);
    sponsor->setMinimumHeight(36);
    sponsor->setCursor(Qt::PointingHandCursor);
    l->addWidget(sponsor);

    auto* row = new QHBoxLayout;
    auto* never = new QCheckBox(QStringLiteral("Don't show this again"), this);
    auto* later = new QPushButton(QStringLiteral("Maybe later"), this);
    later->setProperty("flat", true);
    row->addWidget(never);
    row->addStretch(1);
    row->addWidget(later);
    l->addLayout(row);

    connect(sponsor, &QPushButton::clicked, this, [this] {
        QDesktopServices::openUrl(QUrl(QString::fromLatin1(kSponsorUrl)));
        accept();
    });
    connect(later, &QPushButton::clicked, this, &QDialog::reject);
    connect(never, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("ui/showSponsor", !on); });
}

bool SponsorDialog::shouldShow() { return QSettings().value("ui/showSponsor", true).toBool(); }

void SponsorDialog::showIfNeeded(QWidget* parent) {
    if (!shouldShow()) return;
    SponsorDialog d(parent);
    Theme::styleWindow(&d);
    d.exec();
}

} // namespace halfstar
