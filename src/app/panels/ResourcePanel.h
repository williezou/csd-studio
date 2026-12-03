#pragma once

#include <QFileSystemModel>
#include <QHash>
#include <QLabel>
#include <QPoint>
#include <QLineEdit>
#include <QPixmap>
#include <QSize>
#include <QSortFilterProxyModel>
#include <QTreeView>
#include <QWidget>

class QFrame;
class QTimer;

namespace csdstudio::app {

class ResourceTreeModel;

class ResourcePanel : public QWidget {
    Q_OBJECT

public:
    explicit ResourcePanel(QWidget* parent = nullptr);
    ~ResourcePanel() override;

    void setRootPath(const QString& rootDir);
    QString rootPath() const { return rootPath_; }
    // Rebuilds the directory tree (and its atlas/CSD/resource thumbnails).
    void refresh();
    // User-triggered refresh: rebuilds the tree, then asks the main window to reload
    // open CSD documents and atlas editors that may depend on changed files.
    void refreshAll();
    // Re-scans .csi atlas projects and repaints the violet "atlas source" badges.
    void refreshAtlasMarkers();

signals:
    void csdFileActivated(const QString& csdFilePath);
    void csiFileActivated(const QString& csiFilePath);
    void refreshed();
    void changeWorkspaceRequested();
    // 右键菜单：targetDir 为新文件目标目录；kind 为 Scene/Layer/Node/SpriteSheet。
    void newFileRequested(const QString& targetDir, const QString& kind);
    void renameRequested(const QString& filePath);
    void deleteRequested(const QString& filePath);
    void statusMessage(const QString& message);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void createModels();
    // Applies the search box text and keeps the tree rooted at the mounted
    // workspace. Filtering can invalidate the view's proxy root index, which used
    // to make the panel jump to the filesystem root when the text was cleared.
    void applyFilterText(const QString& text);
    // Re-maps the mounted workspace (or an ancestor proxy index) to the view root
    // after the filter/model changed.
    void syncTreeRootIndex();
    // Re-issues QFileSystemModel::fetchMore for the directories on the current
    // search's match paths. Directories that were not loaded yet are retried once
    // their parents arrive, which makes deep search work on every platform.
    void primeSearchDirs();
    // Rebuilds the file-system model from scratch. QFileSystemModel relies on its
    // watcher to refresh folders and has no public "rescan" API, so re-creating it is
    // the only reliable way to pick up changes the watcher missed.
    void rebuildModel();
    void restoreViewState(const QStringList& expandedPaths, const QString& currentPath);
    QString selectedFilePath() const;
    QStringList expandedFilePaths() const;

    void updatePreviewForPath(const QString& filePath);
    // Preview bar for a frame row: shows the frame name, source size and atlas.
    void updatePreviewForFrame(const QString& plistPath, const QString& frameName,
                               const QSize& sourceSize);
    void showContextMenu(const QPoint& pos);
    void createFolder(const QString& targetDir);
    void importResources(const QString& targetDir);
    void revealInFinder(const QString& path);

    QString imagePathAt(const QPoint& viewportPos) const;
    bool hoverTargetAt(const QPoint& viewportPos, QString* pathOut,
                       QString* frameNameOut) const;
    bool isAtlasSourcePath(const QString& path) const;
    QPixmap hoverPixmap(const QString& path, QSize* sourceSize);
    QPixmap hoverFramePixmap(const QString& plistPath, const QString& frameName,
                             QSize* sourceSize);
    void showHoverPreview();
    void hideHoverPreview();
    void positionHoverPreview(const QPoint& globalPos);

    struct HoverPreviewEntry {
        QPixmap pixmap;
        QSize sourceSize;
    };

    QString rootPath_;
    QStringList searchPrimeDirs_;  // directories on the current search's match paths
    QLabel* rootLabel_ = nullptr;
    QLineEdit* filterEdit_ = nullptr;
    QFileSystemModel* fsModel_ = nullptr;
    QSortFilterProxyModel* proxyModel_ = nullptr;
    // Adds synthetic, draggable frame rows under real `.plist` atlas files while
    // delegating every file row to proxyModel_.
    ResourceTreeModel* treeModel_ = nullptr;
    QTreeView* treeView_ = nullptr;
    QLabel* previewThumb_ = nullptr;
    QLabel* previewMeta_ = nullptr;
    QFrame* hoverPreview_ = nullptr;
    QLabel* hoverPreviewImage_ = nullptr;
    QLabel* hoverPreviewCaption_ = nullptr;
    QTimer* hoverTimer_ = nullptr;
    QString hoverPath_;
    QString hoverFrameName_;
    QHash<QString, HoverPreviewEntry> hoverPreviewCache_;
};

} // namespace csdstudio::app
