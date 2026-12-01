// SPDX-License-Identifier: GPL-3.0-or-later

#include "hspcameraconfig.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>

namespace {
bool check(bool value, const char *message)
{
    if (!value) std::fprintf(stderr, "%s\n", message);
    return value;
}
bool near(double x, double y) { return std::abs(x - y) < 1e-10; }
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc == 4 && QString::fromLocal8Bit(argv[1]) == "--template") {
        HspCameraConfig config;
        QString error;
        const QString output = QString::fromLocal8Bit(argv[3]);
        if (!HspCameraConfigImport::read(QString::fromLocal8Bit(argv[2]), &config, &error)
            || !QDir().mkpath(QFileInfo(output).absolutePath())
            || !HspCameraConfigImport::writeTemplate(output, config, &error)) {
            std::fprintf(stderr, "%s\n", qPrintable(error));
            return 1;
        }
        return 0;
    }
    const QDir fixtures(QString::fromUtf8(HSP_CONFIG_FIXTURE_DIR));
    QString error;
    HspCameraConfig normalized, canon, lang;
    if (!check(HspCameraConfigImport::read(fixtures.filePath("normalized.conf"), &normalized, &error), qPrintable(error))
        || !check(HspCameraConfigImport::read(fixtures.filePath("Canon_EOS_2000D.conf"), &canon, &error), qPrintable(error))
        || !check(HspCameraConfigImport::read(fixtures.filePath("EMU_Canon5D_Sigma8mmFX3.5_EX_DG_proj_radiaan.conf"), &lang, &error), qPrintable(error)))
        return 1;
    if (!check(near(normalized.projectionDivisor, 1) && normalized.projection.size() == 4
               && near(normalized.projection[1], .6427) && near(normalized.projection[3], -.024491)
               && near(normalized.radius, 756) && normalized.responses.size() == 1
               && near(normalized.responses[0].coefficients[0], 1)
               && near(normalized.responses[0].coefficients[2], -.101),
               "Normalized radial and ordinary vignetting polynomials must preserve their coefficients"))
        return 2;
    if (!check(near(canon.projectionDivisor, 827.5) && canon.projection.size() == 4
               && near(canon.projection[1], .5 * 1168.7) && near(canon.projection[3], -.5 * 73.27)
               && canon.responses.size() == 19 && canon.body == "Canon EOS 2000D"
               && canon.manufacturer == "Canon" && canon.lens.isEmpty(),
               "Half-scale absolute geometry, aperture branches and filename suggestions must be recovered"))
        return 3;
    const auto &first = canon.responses[0];
    if (!check(near(first.minimumAperture, 2.5) && near(first.maximumAperture, 2.9)
               && first.coefficients.size() == 7 && near(first.coefficients[0], 1.0014599505032)
               && near(first.coefficients[1], -.098975319006393)
               && near(first.coefficients[6], -.329465231004163),
               "Degree-six fits must retain intercept, signs, ascending order and interval bounds"))
        return 4;
    if (!check(lang.responseModel == "lang2010" && !lang.warnings.isEmpty()
               && lang.body == "Canon 5D" && lang.institution == "EMU"
               && lang.lens == "Sigma8mmFX3.5 EX DG" && lang.lensManufacturer == "Sigma"
               && near(lang.projectionDivisor, 693),
               "Logarithmic fits are unverified Lang candidates; lens decimals must survive filename inference"))
        return 5;

    QTemporaryDir temporary;
    if (!temporary.isValid()) return 6;
    auto load = [&](const QByteArray &geometry, const QByteArray &response, HspCameraConfig &result,
                    const QByteArray &extra = QByteArray()) {
        QFile file(temporary.filePath("custom.conf"));
        if (!file.open(QIODevice::WriteOnly)) return false;
        file.write("#legacy date\nradius=100\ncenter_x=200\ncenter_y=300\n"
                   "bdistortion_fnc=" + geometry + "\nvignetting_fnc=" + response + "\n" + extra);
        file.close();
        return HspCameraConfigImport::read(file.fileName(), &result, &error);
    };
    HspCameraConfig absolute, sparse, ambiguous, unsafe, overlap;
    if (!check(load("63.66197723675814*z", "1-1e-2*Math.pow (z ,2)", absolute)
               && near(absolute.projectionDivisor, 100) && near(absolute.responses[0].coefficients[2], -.01),
               "Endpoint inference must work without a literal 0.5, including scientific notation"))
        return 7;
    if (!check(load("(200/3.141592653589793)*z/2", "1+\\\n  0.1*z", sparse)
               && near(sparse.projectionDivisor, 50) && near(sparse.responses[0].coefficients[1], .1),
               "Property continuations and arithmetic factors must be parsed without evaluation"))
        return 8;
    if (!check(load("2*z", "1", ambiguous) && std::isnan(ambiguous.projectionDivisor)
               && !ambiguous.warnings.isEmpty(), "Ambiguous scale must remain an explicit unresolved value"))
        return 9;
    if (!check(load("r*z; system(\"not executed\")", "run(\"not executed\")", unsafe)
               && unsafe.projection.isEmpty() && unsafe.responses.isEmpty() && unsafe.warnings.size() == 2,
               "Unsupported code must be preserved as text, never evaluated or partially accepted"))
        return 10;
    if (!check(load("r*z", "((Ap >= 2 && Ap <= 3) ? 1 : 0) + ((Ap >= 3 && Ap <= 4) ? 1 : 0)", overlap)
               && overlap.responses.isEmpty() && !overlap.warnings.isEmpty(),
               "Overlapping aperture intervals must require manual transcription"))
        return 11;
    HspCameraConfig invalid;
    if (!check(!load("r*z", "1", invalid, "radius=5\n"), "Duplicate properties must not be silently overwritten"))
        return 12;
    if (!check(load("r*z", "1", invalid, "unknown=\\u0041\\:B\\=C\n")
               && invalid.properties.value("unknown") == "A:B=C", "Java property escaping must be decoded"))
        return 13;
    if (!check(load(QByteArray(100, '(') + "z" + QByteArray(100, ')'), "1", invalid)
               && invalid.projection.isEmpty(), "Deep expressions must be rejected without unbounded recursion"))
        return 14;

    const QString outputDirectory = argc > 1 ? QString::fromLocal8Bit(argv[1]) : temporary.path();
    if (!QDir().mkpath(outputDirectory)) return 15;
    HspCameraConfig literal = normalized;
    literal.sourceName = "Canon_@@SOURCE_HASH@@_\"quoted\".conf";
    const QList<QPair<QString, HspCameraConfig>> examples = {
        {"normalized", normalized}, {"canon", canon}, {"lang", lang}, {"unsafe", unsafe}, {"literal", literal}
    };
    for (const auto &example : examples) {
        const QString output = QDir(outputDirectory).filePath(example.first + ".R");
        if (!check(HspCameraConfigImport::writeTemplate(output, example.second, &error), qPrintable(error)))
            return 16;
        QFile source(HspCameraConfigImport::sourceCopyPath(output));
        QFile script(output);
        if (!check(source.open(QIODevice::ReadOnly) && source.readAll() == example.second.sourceBytes
                   && script.open(QIODevice::ReadOnly), "The source copy must match the input byte for byte"))
            return 17;
        const QByteArray generated = script.readAll();
        if (!check(!generated.contains("reviewed <-") && !generated.contains("build_registry_entry")
                   && !generated.contains("preview_legacy_geometry")
                   && generated.contains("# help(\"new_registry_entry\", package = \"rcaiman.registry\")")
                   && generated.contains("my_entry <- new_registry_entry(")
                   && generated.contains("# If the core reports a small deficit, consult:")
                   && !generated.contains("due to rounded coefficients")
                   && !generated.contains("@@SOURCE_NAME@@") && !generated.contains("eval(parse"),
                   "Templates must use direct suite constructors and contextual help, without wrappers"))
            return 18;
        if (!check(!HspCameraConfigImport::writeTemplate(output, example.second, &error),
                   "Existing templates and source copies must not be overwritten"))
            return 19;
    }
    const QString occupied = temporary.filePath("occupied.R");
    QFile occupiedCopy(HspCameraConfigImport::sourceCopyPath(occupied));
    if (!occupiedCopy.open(QIODevice::WriteOnly) || occupiedCopy.write("keep") != 4) return 20;
    occupiedCopy.close();
    if (!check(!HspCameraConfigImport::writeTemplate(occupied, normalized, &error)
               && !QFileInfo::exists(occupied), "An existing source copy must prevent either output from being replaced"))
        return 21;
    const QString drafts = temporary.filePath("registry_drafts");
    if (!QDir().mkpath(drafts)) return 22;
    QFile snippet(QDir(drafts).filePath("camera_snippet.R"));
    if (!snippet.open(QIODevice::WriteOnly) || snippet.write("stop('not run by the importer')") < 0) return 23;
    snippet.close();
    const QString contextual = QDir(drafts).filePath("contextual.R");
    if (!HspCameraConfigImport::writeTemplate(contextual, normalized, &error, temporary.path())) return 24;
    QFile contextualFile(contextual);
    if (!contextualFile.open(QIODevice::ReadOnly)) return 25;
    const QByteArray contextualText = contextualFile.readAll();
    if (!check(contextualText.contains("path <- \"registry_drafts/camera_snippet.R\"")
               && contextualText.contains("file = \"registry_drafts/normalized_registry_entry.yaml\""),
               "Unique snippets and exports must have portable project-relative paths"))
        return 26;
    if (!QFile::copy(snippet.fileName(), QDir(drafts).filePath("second_snippet.R"))) return 27;
    const QString ambiguousPath = QDir(drafts).filePath("ambiguous.R");
    if (!HspCameraConfigImport::writeTemplate(ambiguousPath, normalized, &error, temporary.path())) return 28;
    QFile ambiguousFile(ambiguousPath);
    if (!ambiguousFile.open(QIODevice::ReadOnly)
        || !check(ambiguousFile.readAll().contains("path <- \"<metadata_rules_snippet.R>\""),
                  "Multiple rules snippets must not be chosen arbitrarily")) return 29;
    std::puts("HSP camera config import checks passed");
    return 0;
}
