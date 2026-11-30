#pragma once

#include <QFileSystemModel>
#include <QLabel>
#include <QLineEdit>
#include <QSortFilterProxyModel>
#include <QTreeView>
#include <QWidget>

namespace csdstudio::app {

class ResourcePanel : public QWidget {
    Q_OBJECT

public:
    explicit ResourcePanel(QWidget* parent = nullptr);

    void setRootPath(const QString& rootDir);
    QString rootPath() const { return rootPath_; }

signals:
    void csdFileActivated(const QString& csdFilePath);
    void changeWorkspaceRequested();

private:
    void updatePreviewForPath(const QString& filePath);

    QString rootPath_;
    QLabel* rootLabel_ = nullptr;
    QLineEdit* filterEdit_ = nullptr;
    QFileSystemModel* fsModel_ = nullptr;
    QSortFilterProxyModel* proxyModel_ = nullptr;
    QTreeView* treeView_ = nullptr;
    QLabel* previewThumb_ = nullptr;
    QLabel* previewMeta_ = nullptr;
};

} // namespace csdstudio::app
