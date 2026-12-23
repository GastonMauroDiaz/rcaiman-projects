// SPDX-License-Identifier: GPL-3.0-or-later
//
// Copyright (C) 2026 GASTON MAURO DIAZ
//
// This file is part of rcaiman-projects.
//
// rcaiman-projects is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// rcaiman-projects is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with rcaiman-projects. If not, see <https://www.gnu.org/licenses/>.
//
// Part of the rcaiman suite.

#include "collectionstylefile.h"

#include <QDir>
#include <QFile>
#include <QTextStream>

namespace {
QString valueAfterColon(const QString &line)
{
    const int separator = line.indexOf(':');
    return separator >= 0 ? line.mid(separator + 1).trimmed() : QString();
}

QString symbolName(PointSymbol symbol)
{
    return symbol == PointSymbol::Cross ? "cross" : "circle";
}

PointSymbol parseSymbol(const QString &value)
{
    return value.compare("cross", Qt::CaseInsensitive) == 0
        ? PointSymbol::Cross : PointSymbol::Circle;
}

QString modeName(RasterRenderMode mode)
{
    return mode == RasterRenderMode::Rgb ? "rgb" : "single_band";
}

RasterRenderMode parseMode(const QString &value)
{
    return value.compare("rgb", Qt::CaseInsensitive) == 0
        ? RasterRenderMode::Rgb : RasterRenderMode::SingleBand;
}

QString rampName(ColorRamp ramp)
{
    switch (ramp) {
    case ColorRamp::RedBlue: return "red_blue";
    case ColorRamp::GreenMagenta: return "green_magenta";
    case ColorRamp::Rainbow: return "rainbow";
    case ColorRamp::Categorical: return "categorical";
    case ColorRamp::ThreeColors: return "three_colors";
    default: return "gray";
    }
}

ColorRamp parseRamp(const QString &value)
{
    if (value == "red_blue") return ColorRamp::RedBlue;
    if (value == "green_magenta") return ColorRamp::GreenMagenta;
    if (value == "rainbow") return ColorRamp::Rainbow;
    if (value == "categorical") return ColorRamp::Categorical;
    if (value == "three_colors") return ColorRamp::ThreeColors;
    return ColorRamp::Gray;
}

QString stretchName(StretchMode mode)
{
    return mode == StretchMode::Gamma ? "gamma" : "linear";
}

StretchMode parseStretch(const QString &value)
{
    // Legacy "none" used the same mapping as linear.
    return value == "gamma" ? StretchMode::Gamma : StretchMode::Linear;
}

QString blendModeName(ImageBlendMode mode)
{
    switch (mode) {
    case ImageBlendMode::Multiply:
        return "multiply";
    case ImageBlendMode::Maximum:
        return "maximum";
    default:
        return "normal";
    }
}

ImageBlendMode parseBlendMode(const QString &value)
{
    if (value.compare("multiply", Qt::CaseInsensitive) == 0)
        return ImageBlendMode::Multiply;
    if (value.compare("maximum", Qt::CaseInsensitive) == 0
        || value.compare("max", Qt::CaseInsensitive) == 0
        || value.compare("lighten", Qt::CaseInsensitive) == 0) {
        return ImageBlendMode::Maximum;
    }
    return ImageBlendMode::Normal;
}

bool parseBool(const QString &value)
{
    return value.compare("true", Qt::CaseInsensitive) == 0
        || value == "1";
}
}

QString CollectionStyleFile::filePath(const QString &collectionDirectory)
{
    return QDir(collectionDirectory).filePath("style.yaml");
}

CollectionStyleData CollectionStyleFile::load(
    const QString &collectionDirectory)
{
    CollectionStyleData data;
    QFile file(filePath(collectionDirectory));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return data;

    QTextStream stream(&file);
    while (!stream.atEnd()) {
        const QString line = stream.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;

        const QString key = line.section(':', 0, 0).trimmed();
        const QString value = valueAfterColon(line);
        if (key == "layer") {
            data.kind = value == "point"
                ? CollectionStyleData::Kind::Point
                : CollectionStyleData::Kind::Image;
        } else if (key == "color") {
            const QColor color(value);
            if (color.isValid())
                data.pointStyle.color = color;
        } else if (key == "size") {
            data.pointStyle.size = value.toDouble();
        } else if (key == "symbol") {
            data.pointStyle.symbol = parseSymbol(value);
        } else if (key == "field") {
            data.pointStyle.labelField =
                value == "none" ? QString() : value;
        } else if (key == "label_size") {
            data.pointStyle.labelSize = value.toDouble();
        } else if (key == "opacity") {
            data.imageStyle.opacity = value.toDouble();
        } else if (key == "blend_mode") {
            data.imageStyle.blendMode = parseBlendMode(value);
        } else if (key == "mode") {
            data.imageStyle.render.mode = parseMode(value);
        } else if (key == "band") {
            data.imageStyle.render.band = qMax(0, value.toInt() - 1);
        } else if (key == "red_band") {
            data.imageStyle.render.redBand = qMax(0, value.toInt() - 1);
        } else if (key == "green_band") {
            data.imageStyle.render.greenBand = qMax(0, value.toInt() - 1);
        } else if (key == "blue_band") {
            data.imageStyle.render.blueBand = qMax(0, value.toInt() - 1);
        } else if (key == "ramp") {
            data.imageStyle.render.colorRamp = parseRamp(value);
        } else if (key == "below_range_color") {
            const QColor color(value);
            if (color.isValid())
                data.imageStyle.render.belowRangeColor = color;
        } else if (key == "within_range_color") {
            const QColor color(value);
            if (color.isValid())
                data.imageStyle.render.withinRangeColor = color;
        } else if (key == "above_range_color") {
            const QColor color(value);
            if (color.isValid())
                data.imageStyle.render.aboveRangeColor = color;
        } else if (key == "stretch") {
            data.imageStyle.render.stretchMode = parseStretch(value);
        } else if (key == "gamma") {
            data.imageStyle.render.gamma = value.toDouble();
        } else if (key == "tail_trim") {
            data.imageStyle.render.tailTrim = parseBool(value);
        } else if (key == "trim_left_tail") {
            data.imageStyle.render.trimLeftTail = parseBool(value);
        } else if (key == "trim_right_tail") {
            data.imageStyle.render.trimRightTail = parseBool(value);
        } else if (key == "trim_percent") {
            data.imageStyle.render.trimPercent = value.toDouble();
        } else if (key == "manual_range_enabled") {
            data.imageStyle.render.manualRangeEnabled = parseBool(value);
        } else if (key == "manual_min") {
            data.imageStyle.render.manualMin = value.toDouble();
        } else if (key == "manual_max") {
            data.imageStyle.render.manualMax = value.toDouble();
        }
    }
    return data;
}

bool CollectionStyleFile::save(const QString &collectionDirectory,
                               const CollectionStyleData &data,
                               QString *errorMessage)
{
    QFile file(filePath(collectionDirectory));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        if (errorMessage)
            *errorMessage = "Could not write style.yaml.";
        return false;
    }

    QTextStream stream(&file);
    stream << "schema_version: 1\n";
    if (data.kind == CollectionStyleData::Kind::Point) {
        stream << "layer: point\n";
        stream << "color: " << data.pointStyle.color.name(QColor::HexRgb) << "\n";
        stream << "size: " << data.pointStyle.size << "\n";
        stream << "symbol: " << symbolName(data.pointStyle.symbol) << "\n";
        stream << "label:\n";
        stream << "  field: "
               << (data.pointStyle.labelField.isEmpty()
                       ? "none" : data.pointStyle.labelField)
               << "\n";
        stream << "  label_size: " << data.pointStyle.labelSize << "\n";
    } else if (data.kind == CollectionStyleData::Kind::Image) {
        const RasterRenderStyle &render = data.imageStyle.render;
        stream << "layer: image\n";
        stream << "opacity: " << data.imageStyle.opacity << "\n";
        stream << "blend_mode: "
               << blendModeName(data.imageStyle.blendMode) << "\n";
        stream << "render:\n";
        stream << "  mode: " << modeName(render.mode) << "\n";
        stream << "  band: " << render.band + 1 << "\n";
        stream << "  red_band: " << render.redBand + 1 << "\n";
        stream << "  green_band: " << render.greenBand + 1 << "\n";
        stream << "  blue_band: " << render.blueBand + 1 << "\n";
        stream << "  ramp: " << rampName(render.colorRamp) << "\n";
        stream << "  below_range_color: " << render.belowRangeColor.name(QColor::HexArgb) << "\n";
        stream << "  within_range_color: " << render.withinRangeColor.name(QColor::HexArgb) << "\n";
        stream << "  above_range_color: " << render.aboveRangeColor.name(QColor::HexArgb) << "\n";
        stream << "  stretch: " << stretchName(render.stretchMode) << "\n";
        stream << "  gamma: " << render.gamma << "\n";
        stream << "  tail_trim: "
               << (render.tailTrim ? "true" : "false") << "\n";
        stream << "  trim_left_tail: "
               << (render.trimLeftTail ? "true" : "false") << "\n";
        stream << "  trim_right_tail: "
               << (render.trimRightTail ? "true" : "false") << "\n";
        stream << "  trim_percent: " << render.trimPercent << "\n";
        stream << "  manual_range_enabled: "
               << (render.manualRangeEnabled ? "true" : "false") << "\n";
        stream.setRealNumberPrecision(17);
        stream << "  manual_min: " << render.manualMin << "\n";
        stream << "  manual_max: " << render.manualMax << "\n";
    } else {
        if (errorMessage)
            *errorMessage = "Unsupported collection style.";
        return false;
    }

    return true;
}

bool CollectionStyleFile::remove(const QString &collectionDirectory,
                                 QString *errorMessage)
{
    const QString path = filePath(collectionDirectory);
    if (!QFile::exists(path) || QFile::remove(path))
        return true;
    if (errorMessage)
        *errorMessage = "Could not remove style.yaml.";
    return false;
}
