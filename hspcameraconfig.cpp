// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 GASTON MAURO DIAZ

#include "hspcameraconfig.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopedValueRollback>
#include <QStringDecoder>

#include <cmath>
#include <stdexcept>

namespace {
using Power = QPair<int, int>; // z power, r power
using Polynomial = QMap<Power, double>;
constexpr double Pi = 3.14159265358979323846;

void fail(const QString &message) { throw std::runtime_error(message.toStdString()); }

class PolynomialParser
{
public:
    explicit PolynomialParser(const QString &text) : m_text(text) {}
    Polynomial parse()
    {
        if (m_text.size() > 65536)
            fail("Expression is too long.");
        Polynomial result = sum();
        skip();
        if (m_pos != m_text.size())
            fail("Unsupported expression syntax.");
        return result;
    }
private:
    void skip() { while (m_pos < m_text.size() && m_text[m_pos].isSpace()) ++m_pos; }
    bool take(QChar ch)
    {
        skip();
        if (m_pos < m_text.size() && m_text[m_pos] == ch) { ++m_pos; return true; }
        return false;
    }
    void require(QChar ch) { if (!take(ch)) fail("Expected a polynomial delimiter."); }
    Polynomial add(Polynomial a, const Polynomial &b, double sign = 1)
    {
        for (auto it = b.cbegin(); it != b.cend(); ++it) {
            const double value = a.value(it.key()) + sign * it.value();
            if (!std::isfinite(value)) fail("Non-finite polynomial coefficient.");
            if (value == 0) a.remove(it.key()); else a[it.key()] = value;
        }
        return a;
    }
    Polynomial multiply(const Polynomial &a, const Polynomial &b)
    {
        if (++m_operations > 10000) fail("Expression is too complex.");
        Polynomial result;
        for (auto x = a.cbegin(); x != a.cend(); ++x) {
            for (auto y = b.cbegin(); y != b.cend(); ++y) {
                const Power power(x.key().first + y.key().first, x.key().second + y.key().second);
                if (power.first > 12 || power.second > 1) fail("Unsupported polynomial powers.");
                result = add(result, {{power, x.value() * y.value()}});
            }
        }
        return result;
    }
    Polynomial sum()
    {
        Polynomial result = product();
        while (true) {
            if (take('+')) result = add(result, product());
            else if (take('-')) result = add(result, product(), -1);
            else return result;
        }
    }
    Polynomial product()
    {
        Polynomial result = unary();
        while (true) {
            if (take('*')) result = multiply(result, unary());
            else if (take('/')) {
                const Polynomial divisor = unary();
                if (divisor.size() != 1 || !divisor.contains(Power(0, 0))
                    || divisor.value(Power(0, 0)) == 0) fail("Only division by a constant is supported.");
                result = multiply(result, {{Power(0, 0), 1 / divisor.value(Power(0, 0))}});
            } else return result;
        }
    }
    Polynomial unary()
    {
        double sign = 1;
        while (true) {
            if (take('-')) sign = -sign;
            else if (!take('+')) break;
        }
        return multiply({{Power(0, 0), sign}}, primary());
    }
    Polynomial primary()
    {
        QScopedValueRollback<int> depth(m_depth, m_depth + 1);
        if (m_depth > 64) fail("Expression nesting is too deep.");
        if (take('(')) { const auto p = sum(); require(')'); return p; }
        skip();
        const QString remaining = m_text.mid(m_pos);
        static const QRegularExpression number("^(?:[0-9]+(?:\\.[0-9]*)?|\\.[0-9]+)(?:[eE][+-]?[0-9]+)?");
        const auto match = number.match(remaining);
        if (match.hasMatch()) {
            bool ok = false;
            const double value = match.captured().toDouble(&ok);
            if (!ok || !std::isfinite(value)) fail("Invalid numeric coefficient.");
            m_pos += match.capturedLength();
            return value == 0 ? Polynomial() : Polynomial{{Power(0, 0), value}};
        }
        if (remaining.startsWith("Math.pow")) {
            m_pos += 8;
            require('(');
            const Polynomial base = sum();
            require(',');
            const Polynomial exponent = sum();
            require(')');
            const double n = exponent.isEmpty() ? 0 : exponent.value(Power(0, 0), -1);
            if (exponent.size() > 1 || n < 0 || n > 12 || n != std::floor(n))
                fail("Only small non-negative integer powers are supported.");
            Polynomial result{{Power(0, 0), 1}};
            for (int i = 0; i < n; ++i) result = multiply(result, base);
            return result;
        }
        if (take('z')) return {{Power(1, 0), 1}};
        if (take('r')) return {{Power(0, 1), 1}};
        fail("Only numeric polynomial expressions in z (and geometry factor r) are supported.");
        return {};
    }
    QString m_text;
    qsizetype m_pos = 0;
    int m_depth = 0, m_operations = 0;
};

QString unescape(const QString &text)
{
    QString result;
    for (qsizetype i = 0; i < text.size(); ++i) {
        QChar ch = text[i];
        if (ch == '\\' && i + 1 < text.size()) {
            ch = text[++i];
            if (ch == 'n') ch = '\n';
            else if (ch == 'r') ch = '\r';
            else if (ch == 't') ch = '\t';
            else if (ch == 'f') ch = '\f';
            else if (ch == 'u') {
                bool ok = false;
                const ushort value = text.mid(i + 1, 4).toUShort(&ok, 16);
                if (!ok || i + 4 >= text.size()) fail("Invalid Unicode escape in config.");
                ch = QChar(value);
                i += 4;
            }
        }
        result += ch;
    }
    return result;
}

QVector<double> coefficients(const Polynomial &p, int rPower)
{
    int degree = 0;
    for (auto it = p.cbegin(); it != p.cend(); ++it) {
        if (it.key().second != rPower) fail("Mixed absolute and relative radial terms.");
        degree = qMax(degree, it.key().first);
    }
    QVector<double> result(degree + 1, 0);
    for (auto it = p.cbegin(); it != p.cend(); ++it) result[it.key().first] = it.value();
    return result;
}

double at(const QVector<double> &p, double z)
{
    double result = 0;
    for (auto it = p.crbegin(); it != p.crend(); ++it) result = result * z + *it;
    return result;
}

QString rNumber(double value)
{
    return std::isfinite(value)
        ? QLocale::c().toString(value, 'g', QLocale::FloatingPointShortest) : "NA_real_";
}

QString rVector(const QVector<double> &values)
{
    if (values.isEmpty()) return "c(NA_real_)";
    QStringList parts;
    for (double value : values) parts.append(rNumber(value));
    return "c(" + parts.join(", ") + ")";
}

QString rText(QString value)
{
    value.replace('\\', "\\\\"); value.replace('"', "\\\"");
    value.replace('\n', "\\n"); value.replace('\r', "\\r"); value.replace('\t', "\\t");
    return '"' + value + '"';
}

QString rOptional(const QString &value) { return value.isEmpty() ? "NULL" : rText(value); }

void inferInstrument(HspCameraConfig &config)
{
    QString name = QFileInfo(config.sourceName).completeBaseName();
    name.replace('_', ' ');
    static const QRegularExpression camera("\\b(Canon|Nikon|Sony|Pentax|Olympus|Fujifilm|Panasonic|Samsung|Leica)(.*)", QRegularExpression::CaseInsensitiveOption);
    const auto match = camera.match(name);
    if (!match.hasMatch()) return;
    config.manufacturer = match.captured(1);
    config.institution = name.left(match.capturedStart()).trimmed();
    QString rest = match.captured(2).trimmed();
    rest.remove(QRegularExpression("\\s+(?:proj|projection|radiaan|radian|equidistant)\\b.*$", QRegularExpression::CaseInsensitiveOption));
    static const QRegularExpression lens("\\b(Sigma|Tamron|Tokina|Samyang|Nikkor|Laowa)(.*)$", QRegularExpression::CaseInsensitiveOption);
    const auto lensMatch = lens.match(rest);
    if (lensMatch.hasMatch()) {
        config.lens = lensMatch.captured().trimmed();
        config.lensManufacturer = lensMatch.captured(1);
        rest = rest.left(lensMatch.capturedStart()).trimmed();
    }
    config.body = (config.manufacturer + " " + rest).trimmed();
}

void readGeometry(HspCameraConfig &config)
{
    const Polynomial polynomial = PolynomialParser(config.properties.value("bdistortion_fnc")).parse();
    bool usesR = false;
    for (auto it = polynomial.cbegin(); it != polynomial.cend(); ++it) usesR |= it.key().second == 1;
    config.projection = coefficients(polynomial, usesR ? 1 : 0);
    if (config.projection.size() < 2 || config.projection[0] != 0)
        fail("Geometry must be a non-zero polynomial with zero intercept.");
    config.projectionAt90 = at(config.projection, Pi / 2);
    const double ratio = config.projectionAt90 / config.radius;
    // These are suggestions at an assumed 90-degree reference, not a frame validation.
    if (std::abs(config.projectionAt90 - 1) <= 0.02) {
        config.projectionDivisor = 1;
        config.geometryInterpretation = usesR ? "Relative-radius polynomial (r factor removed)."
                                             : "Apparently normalized polynomial without an r factor.";
    } else if (!usesR && std::abs(ratio - 0.5) <= 0.01) {
        config.projectionDivisor = config.radius / 2;
        config.geometryInterpretation = "Absolute polynomial already at half-radius scale. Do not halve its coefficients again.";
    } else if (!usesR && std::abs(ratio - 1) <= 0.02) {
        config.projectionDivisor = config.radius;
        config.geometryInterpretation = "Absolute polynomial apparently in the full raw frame.";
    } else {
        config.geometryInterpretation = "Ambiguous geometric scale. Choose projection_divisor explicitly.";
        config.warnings.append(config.geometryInterpretation);
    }
}

void readResponse(HspCameraConfig &config)
{
    const QString text = config.properties.value("vignetting_fnc").trimmed();
    if (text.isEmpty()) { config.warnings.append("No vignetting function was recorded."); return; }
    if (text.contains("Math.log") && text.contains("Ap")) {
        config.responseModel = "lang2010";
        config.warnings.append("Logarithmic model: lang2010 is a candidate only. Compare the original expression with the built-in model. Constants may differ.");
        return;
    }
    QStringList parts;
    if (text.contains('?')) {
        int depth = 0;
        qsizetype begin = 0;
        for (qsizetype i = 0; i < text.size(); ++i) {
            if (text[i] == '(') ++depth;
            else if (text[i] == ')') --depth;
            else if (text[i] == '+' && depth == 0) { parts.append(text.mid(begin, i - begin).trimmed()); begin = i + 1; }
            if (depth < 0) fail("Unbalanced vignetting expression.");
        }
        if (depth != 0) fail("Unbalanced vignetting expression.");
        parts.append(text.mid(begin).trimmed());
    } else parts.append(text);
    static const QString number = "([+]?(?:[0-9]+(?:\\.[0-9]*)?|\\.[0-9]+)(?:[eE][+-]?[0-9]+)?)";
    static const QRegularExpression branch("^\\(\\s*\\(\\s*Ap\\s*>=\\s*" + number
        + "\\s*&&\\s*Ap\\s*<=\\s*" + number + "\\s*\\)\\s*\\?\\s*(.+)\\s*:\\s*0\\s*\\)$",
        QRegularExpression::DotMatchesEverythingOption);
    QVector<HspResponseBranch> responses;
    for (const QString &part : parts) {
        HspResponseBranch response;
        QString polynomial = part;
        if (text.contains('?')) {
            const auto match = branch.match(part);
            if (!match.hasMatch()) fail("Unsupported aperture condition. Original expression preserved.");
            response.minimumAperture = match.captured(1).toDouble();
            response.maximumAperture = match.captured(2).toDouble();
            if (!std::isfinite(response.minimumAperture) || !std::isfinite(response.maximumAperture)
                || response.minimumAperture > response.maximumAperture) fail("Invalid aperture interval.");
            for (const auto &previous : responses) {
                if (response.minimumAperture <= previous.maximumAperture
                    && response.maximumAperture >= previous.minimumAperture) fail("Overlapping aperture intervals require manual review.");
            }
            polynomial = match.captured(3);
        }
        response.coefficients = coefficients(PolynomialParser(polynomial).parse(), 0);
        if (response.coefficients.size() > 7) fail("Radiometry polynomial exceeds degree six.");
        responses.append(response);
    }
    config.responses = responses;
    config.responseModel = "free_form_polynomial";
}
}

bool HspCameraConfigImport::read(const QString &path, HspCameraConfig *config, QString *error)
{
    if (!config) return false;
    *config = {};
    try {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) fail(file.errorString());
        if (file.size() > 1024 * 1024) fail("Camera config exceeds the 1 MB import limit.");
        config->sourceName = QFileInfo(path).fileName();
        config->sourceBytes = file.readAll();
        QStringDecoder utf8(QStringDecoder::Utf8);
        QString text = utf8(config->sourceBytes);
        if (utf8.hasError()) text = QString::fromLatin1(config->sourceBytes);
        text.remove(QChar(0xfeff));
        QString logical;
        for (QString line : text.split('\n')) {
            if (line.endsWith('\r')) line.chop(1);
            line = line.trimmed();
            if (logical.isEmpty() && (line.startsWith('#') || line.startsWith('!'))) {
                if (config->legacyDate.isEmpty()) config->legacyDate = line.mid(1).trimmed();
                continue;
            }
            logical += line;
            int slashes = 0;
            for (qsizetype i = logical.size() - 1; i >= 0 && logical[i] == '\\'; --i) ++slashes;
            if (slashes % 2) { logical.chop(1); continue; }
            if (logical.isEmpty()) continue;
            qsizetype split = 0;
            while (split < logical.size()) {
                if (logical[split] == '\\') { split += 2; continue; }
                if (logical[split] == '=' || logical[split] == ':' || logical[split].isSpace()) break;
                ++split;
            }
            const QString key = unescape(logical.left(split));
            qsizetype value = split;
            while (value < logical.size() && logical[value].isSpace()) ++value;
            if (value < logical.size() && (logical[value] == '=' || logical[value] == ':')) ++value;
            const QString decoded = unescape(logical.mid(value).trimmed());
            if (config->properties.contains(key)) fail("Duplicated config property: " + key);
            config->properties.insert(key, decoded);
            logical.clear();
        }
        if (!logical.isEmpty()) fail("Unfinished property continuation.");
        auto requiredNumber = [&](const char *key) {
            bool ok = false;
            const double n = config->properties.value(key).toDouble(&ok);
            if (!ok || !std::isfinite(n)) fail(QString("Missing or invalid %1.").arg(key));
            return n;
        };
        config->radius = requiredNumber("radius");
        config->centerX = requiredNumber("center_x"); config->centerY = requiredNumber("center_y");
        if (config->radius <= 0) fail("Radius must be positive.");
        inferInstrument(*config);
        try { readGeometry(*config); } catch (const std::exception &e) {
            config->projection.clear(); config->geometryInterpretation = "Geometry requires manual transcription.";
            config->warnings.append(QString::fromUtf8(e.what()));
        }
        try { readResponse(*config); } catch (const std::exception &e) {
            config->warnings.append(QString::fromUtf8(e.what()));
        }
        return true;
    } catch (const std::exception &e) {
        if (error) *error = QString::fromUtf8(e.what());
        return false;
    }
}

QString HspCameraConfigImport::sourceCopyPath(const QString &templatePath)
{
    const QFileInfo info(templatePath);
    return info.absoluteDir().filePath(info.completeBaseName() + ".source.conf");
}

bool HspCameraConfigImport::writeTemplate(const QString &path, const HspCameraConfig &config,
                                         QString *error, const QString &projectRoot)
{
    try {
        const QString copyPath = sourceCopyPath(path);
        if (QFileInfo::exists(path) || QFileInfo::exists(copyPath)) fail("Existing templates or source copies are not overwritten. Choose another name.");
        QFile resource(":/templates/hsp_registry_entry.R.in");
        if (!resource.open(QIODevice::ReadOnly)) fail("Registry template resource is missing.");
        const QString pattern = QString::fromUtf8(resource.readAll());
        const QString hash = QString::fromLatin1(QCryptographicHash::hash(config.sourceBytes, QCryptographicHash::Sha256).toHex());
        const QDir outputDirectory = QFileInfo(path).absoluteDir();
        const QDir rulesDirectory(projectRoot.isEmpty() ? outputDirectory.absolutePath()
                                                       : QDir(projectRoot).filePath("registry_drafts"));
        const QFileInfoList snippets = rulesDirectory.entryInfoList(
            {"*_snippet.R", "*_snippet.r"}, QDir::Files, QDir::Name);
        const auto scriptPath = [&](const QString &absolutePath) {
            return QDir::fromNativeSeparators(projectRoot.isEmpty() ? absolutePath
                : QDir(projectRoot).relativeFilePath(absolutePath));
        };
        const QString rulesPath = snippets.size() == 1
            ? scriptPath(snippets.first().absoluteFilePath()) : "<metadata_rules_snippet.R>";
        const QString snapshotPath = scriptPath(outputDirectory.filePath(
            QFileInfo(config.sourceName).completeBaseName() + "_registry_entry.yaml"));
        QMap<QString, QString> values = {
            {"SOURCE_NAME", rText(config.sourceName)}, {"SOURCE_COPY", rText(QFileInfo(copyPath).fileName())},
            {"SOURCE_HASH", rText(hash)}, {"LEGACY_DATE", rText(config.legacyDate)},
            {"LEGACY_RADIUS", rNumber(config.radius)}, {"CENTER", rVector({config.centerX, config.centerY})},
            {"DCRAW", rText(config.properties.value("dcraw_param"))}, {"BYTE_ORDER", rText(config.properties.value("byte_order"))},
            {"ORIGINAL_GEOMETRY", rText(config.properties.value("bdistortion_fnc"))},
            {"ORIGINAL_RESPONSE", rText(config.properties.value("vignetting_fnc"))},
            {"ID", rText(QFileInfo(config.sourceName).completeBaseName())},
            {"BODY", rOptional(config.body)}, {"MANUFACTURER", rOptional(config.manufacturer)},
            {"LENS", rOptional(config.lens)}, {"LENS_MANUFACTURER", rOptional(config.lensManufacturer)},
            {"INSTITUTION", rOptional(config.institution)}, {"PROJECTION", rVector(config.projection)},
            {"DIVISOR", rNumber(config.projectionDivisor)}, {"AT_90", rNumber(config.projectionAt90)},
            {"INTERPRETATION", rText(config.geometryInterpretation)},
            {"WARNINGS", rText(config.warnings.join("\n"))}, {"RESPONSE_MODEL", rOptional(config.responseModel)},
            {"RULES_PATH", rText(rulesPath)}, {"EXPORT_PATH", rText(snapshotPath)},
            {"PATH_HINT", projectRoot.isEmpty() ? "Paths below are absolute."
                                               : "Paths below are relative to the project root."},
            {"RULES_HINT", snippets.size() == 1 ? "One rules snippet was found. Confirm it belongs to this instrument."
                                              : "No unique rules snippet was found. Replace path with the appropriate .R snippet."}
        };
        QStringList responses;
        for (qsizetype i = 0; i < config.responses.size(); ++i) {
            const auto &branch = config.responses[i];
            const QString interval = std::isfinite(branch.minimumAperture)
                ? "Source aperture interval: [" + rNumber(branch.minimumAperture) + ", "
                    + rNumber(branch.maximumAperture) + "]. Choose its calibrated nominal aperture."
                : "No aperture was recorded. Use 0 only if the calibration applies to any aperture.";
            responses.append("    # " + interval + "\n    " + rText("APERTURE_" + QString::number(i + 1))
                + " = list(\"BAND\" = " + rVector(branch.coefficients) + ")");
        }
        values["RESPONSE_PARAMETERS"] = responses.isEmpty() ? "NULL"
            : "list(\n" + responses.join(",\n") + "\n  )";
        values["RESPONSE_HINT"] = config.responseModel == "free_form_polynomial"
            ? "Replace APERTURE_* and BAND below. Coefficients include the fitted intercept and use radians."
            : config.responseModel == "lang2010"
                ? "lang2010 is a candidate, not a confirmed equivalent: compare source constants and Blue-band applicability."
                : "No supported response was recovered. Complete this block from the original, or omit radiometry.";
        // Substitute only tokens from the resource, never tokens introduced by input data.
        static const QRegularExpression token("@@([A-Z_0-9]+)@@");
        QString rendered;
        qsizetype begin = 0;
        auto matches = token.globalMatch(pattern);
        while (matches.hasNext()) {
            const auto match = matches.next();
            if (!values.contains(match.captured(1))) fail("Unknown registry template token.");
            rendered += pattern.mid(begin, match.capturedStart() - begin) + values.value(match.captured(1));
            begin = match.capturedEnd();
        }
        rendered += pattern.mid(begin);
        QSaveFile original(copyPath), script(path);
        const QByteArray bytes = rendered.toUtf8();
        if (!original.open(QIODevice::WriteOnly) || !script.open(QIODevice::WriteOnly)
            || original.write(config.sourceBytes) != config.sourceBytes.size()
            || script.write(bytes) != bytes.size()) fail("Could not write the template and original config copy.");
        if (!original.commit()) fail("Could not save the original config copy.");
        if (!script.commit()) { QFile::remove(copyPath); fail("Could not save the registry template."); }
        return true;
    } catch (const std::exception &e) {
        if (error) *error = QString::fromUtf8(e.what());
        return false;
    }
}
