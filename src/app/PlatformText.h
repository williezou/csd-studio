#pragma once

#include <QKeySequence>
#include <QString>

namespace csdstudio {

// Platform-correct shortcut text for labels and tooltips. Qt already renders
// QAction shortcuts natively; these helpers cover hand-written strings.
inline QString modifierKeyLabel() {
#ifdef Q_OS_MACOS
    return QStringLiteral("⌘");
#else
    return QStringLiteral("Ctrl");
#endif
}

inline QString shortcutText(QKeySequence::StandardKey key) {
    return QKeySequence(key).toString(QKeySequence::NativeText);
}

inline QString duplicateShortcutText() {
    return QKeySequence(Qt::CTRL | Qt::Key_D).toString(QKeySequence::NativeText);
}

} // namespace csdstudio
