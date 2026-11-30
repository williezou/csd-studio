#pragma once

#include <QDialog>
#include <QHash>
#include <QPixmap>
#include <QString>
#include <QStringList>
#include <QVector>

#include "renderer/PlistAtlas.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace csdstudio::core {
class WorkspacePaths;
}

namespace csdstudio::app {

// Lets the user pick a subimage from a TexturePacker/Cocos `.plist` atlas.
// The result is written back as a MarkedSubImage resource reference
// (`Path` = frame key, `Plist` = atlas plist relative path).
class PlistFramePickerDialog : public QDialog {
    Q_OBJECT

public:
    PlistFramePickerDialog(const core::WorkspacePaths& paths,
                           const QString& initialPlistPath,
                           const QString& initialFrameName,
                           QWidget* parent = nullptr);

    // Atlas plist path relative to the workspace res/csd root.
    QString plistRelativePath() const { return plistRelPath_; }
    // Frame key exactly as stored in the plist (usually including subdirectories).
    QString frameName() const;

private:
    void buildUi();
    void discoverPlists();
    void loadPlist(const QString& absolutePath, const QString& preferredFrame);
    void refreshFrameList(const QString& preferredFrame = QString());
    void updatePreview();
    void acceptIfFrameSelected();

    const core::WorkspacePaths& paths_;
    renderer::PlistAtlas atlas_;
    QString plistAbsPath_;
    QString plistRelPath_;
    QVector<int> visibleFrames_;
    QHash<QString, QPixmap> thumbnailCache_;
    bool loading_ = false;

    QComboBox* plistCombo_ = nullptr;
    QLineEdit* filterEdit_ = nullptr;
    QTableWidget* frameTable_ = nullptr;
    QLabel* preview_ = nullptr;
    QLabel* previewInfo_ = nullptr;
    QLabel* status_ = nullptr;
    QPushButton* okButton_ = nullptr;
};

} // namespace csdstudio::app
