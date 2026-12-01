// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 GASTON MAURO DIAZ

#ifndef HSPCAMERACONFIG_H
#define HSPCAMERACONFIG_H

#include <QByteArray>
#include <QMap>
#include <QStringList>
#include <QVector>
#include <limits>

struct HspResponseBranch {
    double minimumAperture = std::numeric_limits<double>::quiet_NaN();
    double maximumAperture = std::numeric_limits<double>::quiet_NaN();
    QVector<double> coefficients;
};

struct HspCameraConfig {
    QString sourceName;
    QByteArray sourceBytes;
    QString legacyDate;
    QMap<QString, QString> properties;
    QString body, manufacturer, lens, lensManufacturer, institution;
    double radius = 0, centerX = 0, centerY = 0;
    QVector<double> projection;
    double projectionDivisor = std::numeric_limits<double>::quiet_NaN();
    double projectionAt90 = std::numeric_limits<double>::quiet_NaN();
    QString geometryInterpretation;
    QString responseModel;
    QVector<HspResponseBranch> responses;
    QStringList warnings;
};

namespace HspCameraConfigImport {
bool read(const QString &path, HspCameraConfig *config, QString *error = nullptr);
QString sourceCopyPath(const QString &templatePath);
bool writeTemplate(const QString &templatePath, const HspCameraConfig &config,
                   QString *error = nullptr, const QString &projectRoot = QString());
}

#endif
