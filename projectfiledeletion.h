// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

namespace ProjectFileDeletion {
bool removeDirectory(const QString &absolutePath, QString *errorMessage = nullptr);
}
