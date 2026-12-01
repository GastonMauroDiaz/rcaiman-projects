// SPDX-License-Identifier: GPL-3.0-or-later

#include "projectfiledeletion.h"

#include <QDir>

#ifdef Q_OS_WIN
#include <windows.h>

namespace {
QString windowsError(DWORD code)
{
    wchar_t message[1024] = {};
    const DWORD length = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, 0, message, 1024, nullptr);
    return QStringLiteral("%1 (Windows error %2)")
        .arg(length ? QString::fromWCharArray(message, length).trimmed()
                    : QStringLiteral("The operation failed."))
        .arg(code);
}
}
#endif

bool ProjectFileDeletion::removeDirectory(const QString &absolutePath, QString *errorMessage)
{
    if (errorMessage)
        errorMessage->clear();
    if (!QDir::isAbsolutePath(absolutePath) || QDir(absolutePath).isRoot()) {
        if (errorMessage)
            *errorMessage = QStringLiteral("Refusing to delete a root or a relative directory path.");
        return false;
    }

    if (QDir(absolutePath).removeRecursively())
        return true;

#ifdef Q_OS_WIN
    QString nativePath = QDir::toNativeSeparators(QDir(absolutePath).absolutePath());
    if (!nativePath.startsWith(QStringLiteral("\\\\?\\"))) {
        nativePath = nativePath.startsWith(QStringLiteral("\\\\"))
            ? QStringLiteral("\\\\?\\UNC\\") + nativePath.mid(2)
            : QStringLiteral("\\\\?\\") + nativePath;
    }
    const auto *path = reinterpret_cast<const wchar_t*>(nativePath.utf16());
    // Ask Windows for the precise failure, without another recursive attempt.
    if (RemoveDirectoryW(path))
        return true;
    DWORD failure = GetLastError();
    const DWORD attributes = GetFileAttributesW(path);
    bool restoreFailed = false;
    if (failure == ERROR_ACCESS_DENIED && attributes != INVALID_FILE_ATTRIBUTES
        && (attributes & FILE_ATTRIBUTE_DIRECTORY) && (attributes & FILE_ATTRIBUTE_READONLY)) {
        // ReadOnly is an attribute, not an ACL. Only change this directory's bit.
        if (SetFileAttributesW(path, attributes & ~FILE_ATTRIBUTE_READONLY)) {
            if (RemoveDirectoryW(path))
                return true;
            failure = GetLastError();
            const DWORD current = GetFileAttributesW(path);
            // Preserve any other attributes changed meanwhile (e.g. by a sync client).
            restoreFailed = current == INVALID_FILE_ATTRIBUTES
                || !SetFileAttributesW(path, current | FILE_ATTRIBUTE_READONLY);
        } else {
            failure = GetLastError();
        }
    }
    if (errorMessage) {
        *errorMessage = windowsError(failure);
        if (restoreFailed)
            *errorMessage += QStringLiteral("\nThe folder's ReadOnly attribute could not be restored.");
    }
#else
    if (errorMessage)
        *errorMessage = QStringLiteral("The folder or some of its contents could not be removed. "
                                       "Check permissions and whether another application is using them.");
#endif
    return false;
}
