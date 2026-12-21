// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 GASTON MAURO DIAZ

#ifndef PROJECTFILEOPENPOLICY_H
#define PROJECTFILEOPENPOLICY_H

#include <QList>
#include <QString>

class QFileInfo;
class QUrl;

namespace ProjectFileOpenPolicy {

enum class Action {
    Ignore,
    OpenTiff,
    OpenExternal,
    ConfirmExternal
};

Action doubleClickAction(const QFileInfo &info);
QString droppedProjectRoot(const QList<QUrl> &urls);

}

#endif
