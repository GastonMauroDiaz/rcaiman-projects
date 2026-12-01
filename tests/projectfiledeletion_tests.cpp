// SPDX-License-Identifier: GPL-3.0-or-later

#include "projectfiledeletion.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
bool check(bool condition, const char *message)
{
    if (!condition)
        qCritical() << message;
    return condition;
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir temp;
    if (!temp.isValid())
        return 1;
    const QDir root(temp.path());
    const QString plain = root.filePath("plain");
    const QString tree = root.filePath("tree");
    QString error;
    if (!root.mkdir("plain") || !QDir().mkpath(tree + "/child"))
        return 2;
    QFile content(tree + "/child/.hidden");
    if (!content.open(QIODevice::WriteOnly) || content.write("test") != 4)
        return 3;
    content.close();
    if (!check(ProjectFileDeletion::removeDirectory(plain, &error) && error.isEmpty()
               && ProjectFileDeletion::removeDirectory(tree, &error) && !QFileInfo::exists(tree),
               "Normal empty and populated directories must still be deleted"))
        return 4;
    if (!check(!ProjectFileDeletion::removeDirectory("relative", &error) && !error.isEmpty()
               && !ProjectFileDeletion::removeDirectory(root.rootPath(), &error),
               "Root and relative paths must be rejected"))
        return 5;

#ifdef Q_OS_WIN
    const auto flags = [](const QString &path) {
        return GetFileAttributesW(reinterpret_cast<const wchar_t*>(path.utf16()));
    };
    const auto setFlags = [](const QString &path, DWORD value) {
        return SetFileAttributesW(reinterpret_cast<const wchar_t*>(path.utf16()), value);
    };
    const DWORD parentBefore = flags(root.path());
    const QString readonly = root.filePath("readonly");
    if (!root.mkdir("readonly") || !setFlags(readonly, flags(readonly) | FILE_ATTRIBUTE_READONLY))
        return 6;
    if (!check(ProjectFileDeletion::removeDirectory(readonly, &error) && !QFileInfo::exists(readonly)
               && error.isEmpty() && flags(root.path()) == parentBefore,
               "Delete must handle ReadOnly without changing the parent directory"))
        return 7;

    const QString locked = root.filePath("locked");
    if (!root.mkdir("locked"))
        return 8;
    const DWORD before = flags(locked) | FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN;
    if (!setFlags(locked, before))
        return 9;
    HANDLE handle = CreateFileW(reinterpret_cast<const wchar_t*>(locked.utf16()), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return 10;
    const bool removed = ProjectFileDeletion::removeDirectory(locked, &error);
    const DWORD after = flags(locked);
    CloseHandle(handle);
    if (!check(!removed && after == before && error.contains("Windows error")
               && flags(root.path()) == parentBefore,
               "A locked folder must retain its attributes and report a Windows error"))
        return 11;
    if (!check(ProjectFileDeletion::removeDirectory(locked, &error) && error.isEmpty(),
               "The ReadOnly folder must be deletable after its lock is released"))
        return 12;
#endif
    return 0;
}
