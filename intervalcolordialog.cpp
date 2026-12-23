// SPDX-License-Identifier: GPL-3.0-or-later

#include "intervalcolordialog.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>

IntervalColorDialog::IntervalColorDialog(const QColor &color, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Choose interval color");
    auto *layout = new QVBoxLayout(this);
    QColor opaque = color.isValid() ? color : QColor(Qt::black);
    opaque.setAlpha(255);
    m_picker = new QColorDialog(opaque, this);
    m_picker->setObjectName("IntervalColorPicker");
    m_picker->setOptions(QColorDialog::DontUseNativeDialog | QColorDialog::NoButtons);
    m_picker->setWindowFlags(Qt::Widget);
    layout->addWidget(m_picker);

    m_transparent = new QCheckBox("Transparent", this);
    m_transparent->setObjectName("IntervalTransparent");
    m_transparent->setChecked(color.alpha() == 0);
    m_picker->setEnabled(!m_transparent->isChecked());
    connect(m_transparent, &QCheckBox::toggled, m_picker,
            [this](bool transparent) { m_picker->setEnabled(!transparent); });
    layout->addWidget(m_transparent);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

QColor IntervalColorDialog::selectedColor() const
{
    QColor color = m_picker->currentColor();
    color.setAlpha(m_transparent->isChecked() ? 0 : 255);
    return color;
}

QColor IntervalColorDialog::getColor(const QColor &color, QWidget *parent)
{
    IntervalColorDialog dialog(color, parent);
    return dialog.exec() == QDialog::Accepted ? dialog.selectedColor() : QColor();
}

void IntervalColorDialog::updateSwatch(QPushButton *button, const QColor &color,
                                      const QString &description)
{
    if (button->property("intervalColor").value<QColor>() != color || button->icon().isNull()) {
        const QSize size(24, 16);
        const qreal ratio = button->devicePixelRatioF();
        QPixmap pixmap(qRound(size.width() * ratio), qRound(size.height() * ratio));
        pixmap.setDevicePixelRatio(ratio);
        QPainter painter(&pixmap);
        for (int y = 0; y < size.height(); y += 4) {
            for (int x = 0; x < size.width(); x += 4) {
                painter.fillRect(x, y, 4, 4, (x / 4 + y / 4) % 2
                    ? QColor(160, 160, 160) : QColor(240, 240, 240));
            }
        }
        painter.fillRect(QRect(QPoint(), size), color);
        painter.end();
        button->setIcon(QIcon(pixmap));
        button->setIconSize(size);
        button->setStyleSheet("QPushButton { padding: 0; border: 1px solid palette(mid); }");
        button->setProperty("intervalColor", color);
    }
    const QString value = color.alpha() == 0 ? QStringLiteral("Transparent")
                                            : color.name(QColor::HexRgb);
    button->setAccessibleName(QStringLiteral("%1: %2").arg(description, value));
    button->setToolTip(QStringLiteral("%1: %2").arg(description, value));
}
