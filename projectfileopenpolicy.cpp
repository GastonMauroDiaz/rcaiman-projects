// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 GASTON MAURO DIAZ

#include "projectfileopenpolicy.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>
#include <QUrl>

ProjectFileOpenPolicy::Action ProjectFileOpenPolicy::doubleClickAction(
    const QFileInfo &info)
{
    if (!info.isFile())
        return Action::Ignore;

    const QString extension = info.suffix().toLower();
    if (extension == "tif" || extension == "tiff")
        return Action::OpenTiff;
    if (extension == "csv")
        return Action::Ignore;

    // Opening these files can run code instead of launching an editor.
    // This is a confirmation policy, not a security boundary.
    static const QStringList executableExtensions = {
        "exe", "com", "scr", "pif", "bat", "cmd", "msi", "msp",
        "msix", "msixbundle", "appx", "appxbundle", "reg", "lnk", "url",
        "ps1", "psm1", "psd1", "vbs", "vbe", "js", "jse", "wsf", "wsh", "hta",
        "r", "rscript", "py", "pyw", "sh", "bash", "zsh", "fish", "ksh", "csh",
        "pl", "pm", "rb", "lua", "tcl", "jl", "jar", "desktop"
    };
    if (info.isExecutable() || executableExtensions.contains(extension))
        return Action::ConfirmExternal;

    return Action::OpenExternal;
}

QString ProjectFileOpenPolicy::droppedProjectRoot(const QList<QUrl> &urls)
{
    if (urls.size() != 1 || !urls.first().isLocalFile())
        return {};
    const QFileInfo folder(urls.first().toLocalFile());
    if (!folder.isDir()
        || !QFileInfo(QDir(folder.absoluteFilePath()).filePath("project.yaml")).isFile())
        return {};
    return folder.absoluteFilePath();
}
