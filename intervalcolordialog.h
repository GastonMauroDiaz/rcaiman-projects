// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef INTERVALCOLORDIALOG_H
#define INTERVALCOLORDIALOG_H

#include <QColor>
#include <QDialog>

class QCheckBox;
class QColorDialog;
class QPushButton;

class IntervalColorDialog : public QDialog
{
    Q_OBJECT

public:
    explicit IntervalColorDialog(const QColor &color, QWidget *parent = nullptr);

    QColor selectedColor() const;
    static QColor getColor(const QColor &color, QWidget *parent = nullptr);
    static void updateSwatch(QPushButton *button, const QColor &color,
                             const QString &description);

private:
    QColorDialog *m_picker = nullptr;
    QCheckBox *m_transparent = nullptr;
};

#endif // INTERVALCOLORDIALOG_H
