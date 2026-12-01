// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 GASTON MAURO DIAZ

#ifndef PROJECTFILEOPENPOLICY_H
#define PROJECTFILEOPENPOLICY_H

class QFileInfo;

namespace ProjectFileOpenPolicy {

enum class Action {
    Ignore,
    OpenTiff,
    OpenExternal,
    ConfirmExternal
};

Action doubleClickAction(const QFileInfo &info);

}

#endif
