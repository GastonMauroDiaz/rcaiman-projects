// SPDX-License-Identifier: GPL-3.0-or-later

#include "projectfileopenpolicy.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <QTemporaryDir>
#include <QUrl>

#include <cstdio>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!directory.isValid())
        return 1;

    using Action = ProjectFileOpenPolicy::Action;
    auto check = [&](const QString &name, Action expected) {
        const QString path = QDir(directory.path()).filePath(name);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            return false;
        file.close();
        if (!file.setPermissions(QFile::ReadOwner | QFile::WriteOwner))
            return false;
        const Action actual = ProjectFileOpenPolicy::doubleClickAction(QFileInfo(path));
        if (actual != expected) {
            std::fprintf(stderr, "Wrong double-click action for %s: %d, expected %d\n",
                         qPrintable(name), int(actual), int(expected));
            return false;
        }
        return true;
    };

    // Contents are deliberately not TIFFs: a load error must never cause an
    // external-open fallback, and routing must not read or parse the file.
    for (const QString &name : {"image.tif", "image.TIFF", "image.TiF"}) {
        if (!check(name, Action::OpenTiff))
            return 2;
    }
    for (const QString &name : {"points.csv", "points.CSV", "table.CsV"}) {
        if (!check(name, Action::Ignore))
            return 3;
    }
    for (const QString &name : {
             "DSCN4377.JPG", "image.jpeg", "image.PNG", "image.bmp",
             "README.md", "collection.yaml", "rules.yml", "project.json",
             "table.tsv", "notes.txt", "report.pdf", "page.html", "no_extension"}) {
        if (!check(name, Action::OpenExternal))
            return 4;
    }
    for (const QString &name : {
             "script.R", "script.rscript", "script.py", "script.pyw", "script.sh",
             "script.bat", "script.CMD", "script.ps1", "script.psm1", "script.vbs",
             "script.js", "script.hta", "script.jar", "program.exe", "program.com",
             "program.scr", "setup.msi", "setup.msix", "settings.reg", "link.url"}) {
        if (!check(name, Action::ConfirmExternal))
            return 5;
    }
    for (const QString &name : {"folder", "folder.tif", "folder.csv", "folder.exe"}) {
        const QString path = QDir(directory.path()).filePath(name);
        if (!QDir().mkdir(path)
            || ProjectFileOpenPolicy::doubleClickAction(QFileInfo(path)) != Action::Ignore) {
            return 6;
        }
    }
    if (ProjectFileOpenPolicy::doubleClickAction(QFileInfo()) != Action::Ignore
        || ProjectFileOpenPolicy::doubleClickAction(QFileInfo(
               QDir(directory.path()).filePath("missing.png"))) != Action::Ignore) {
        return 7;
    }
#ifndef Q_OS_WIN
    const QString executable = QDir(directory.path()).filePath("no_extension");
    if (!QFile::setPermissions(executable,
            QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)
        || ProjectFileOpenPolicy::doubleClickAction(QFileInfo(executable))
            != Action::ConfirmExternal) {
        return 8;
    }
#endif
    const QDir root(directory.path());
    const QString projectPath = root.filePath("project with spaces");
    if (!QDir().mkpath(projectPath))
        return 9;
    QFile descriptor(QDir(projectPath).filePath("project.yaml"));
    if (!descriptor.open(QIODevice::WriteOnly) || descriptor.write("project_name: Test\n") < 0)
        return 10;
    descriptor.close();
    const QUrl projectUrl = QUrl::fromLocalFile(projectPath);
    const QUrl fileUrl = QUrl::fromLocalFile(descriptor.fileName());
    const auto droppedRoot = ProjectFileOpenPolicy::droppedProjectRoot;
    if (droppedRoot({projectUrl}) != projectPath
        || !droppedRoot({}).isEmpty() || !droppedRoot({projectUrl, projectUrl}).isEmpty()
        || !droppedRoot({projectUrl, fileUrl}).isEmpty() || !droppedRoot({fileUrl}).isEmpty()
        || !droppedRoot({QUrl("https://example.com/project")}).isEmpty()
        || !droppedRoot({QUrl::fromLocalFile(root.filePath("missing"))}).isEmpty()
        || !droppedRoot({QUrl::fromLocalFile(root.path())}).isEmpty()
        || !droppedRoot({QUrl::fromLocalFile(root.filePath("folder.tif"))}).isEmpty())
        return 11;
    if (!QDir().mkdir(root.filePath("descriptor_is_folder"))
        || !QDir().mkdir(root.filePath("descriptor_is_folder/project.yaml"))
        || !droppedRoot({QUrl::fromLocalFile(root.filePath("descriptor_is_folder"))}).isEmpty())
        return 12;
    QFile tiffNamedProject(root.filePath("folder.tif/project.yaml"));
    if (!tiffNamedProject.open(QIODevice::WriteOnly))
        return 13;
    tiffNamedProject.close();
    if (droppedRoot({QUrl::fromLocalFile(root.filePath("folder.tif"))})
        != root.filePath("folder.tif"))
        return 14;
    return 0;
}
