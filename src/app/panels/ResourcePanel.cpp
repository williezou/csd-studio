#include "app/panels/ResourcePanel.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QImageReader>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QSet>
#include <QUrl>
#include <QVBoxLayout>
#include <utility>

#include "app/DragDrop.h"
#include "app/ImageViewerDialog.h"
#include "app/ResourceAudit.h"

namespace csdstudio::app {

namespace {

QString normalizedFilePath(const QString& path) {
    const QString canonical = QFileInfo(path).canonicalFilePath();
    return canonical.isEmpty() ? QDir::cleanPath(QFileInfo(path).absoluteFilePath()) : canonical;
}

// File icon with an orange dot in its top-left corner, marking images that are packed
// into a .csi atlas.
QIcon iconWithAtlasDot(const QIcon& base) {
    constexpr int kLogicalSize = 16;
    constexpr qreal kDpr = 2.0;
    QPixmap pm = base.pixmap(QSize(kLogicalSize * 2, kLogicalSize * 2));
    if (pm.isNull()) {
        pm = QPixmap(static_cast<int>(kLogicalSize * kDpr),
                     static_cast<int>(kLogicalSize * kDpr));
        pm.fill(Qt::transparent);
    } else if (pm.width() != static_cast<int>(kLogicalSize * kDpr) ||
               pm.height() != static_cast<int>(kLogicalSize * kDpr)) {
        pm = pm.scaled(static_cast<int>(kLogicalSize * kDpr),
                       static_cast<int>(kLogicalSize * kDpr), Qt::KeepAspectRatio,
                       Qt::SmoothTransformation);
    }
    pm.setDevicePixelRatio(kDpr);

    QPainter painter(&pm);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(28, 30, 34), 0.6 * kDpr));
    painter.setBrush(QColor(255, 149, 0)); // orange
    painter.drawEllipse(QPointF(2.5 * kDpr, 2.5 * kDpr), 1.6 * kDpr, 1.6 * kDpr);
    painter.end();

    QIcon icon = base;
    icon.addPixmap(pm);
    return icon;
}

// QFileSystemModel only needs to hand out file URLs here. The custom payload lets
// InspectorPanel identify drops that came from this tree without guessing.
class ResourceFileSystemModel : public QFileSystemModel {
public:
    using QFileSystemModel::QFileSystemModel;

    void setAtlasSourceFiles(QSet<QString> files) {
        atlasSourceFiles_ = std::move(files);
        atlasIconCache_.clear();
    }

    QVariant data(const QModelIndex& index, int role) const override {
        if (role == Qt::DecorationRole && index.isValid() && !isDir(index)) {
            const QString key = normalizedFilePath(filePath(index));
            if (atlasSourceFiles_.contains(key)) {
                auto it = atlasIconCache_.constFind(key);
                if (it == atlasIconCache_.constEnd()) {
                    it = atlasIconCache_.insert(
                        key, iconWithAtlasDot(
                                 QFileSystemModel::data(index, role).value<QIcon>()));
                }
                return it.value();
            }
        }
        return QFileSystemModel::data(index, role);
    }

    Qt::ItemFlags flags(const QModelIndex& index) const override {
        Qt::ItemFlags result = QFileSystemModel::flags(index);
        result &= ~(Qt::ItemIsEditable | Qt::ItemIsDropEnabled);
        if (QFileInfo(filePath(index)).isFile()) {
            result |= Qt::ItemIsDragEnabled;
        } else {
            result &= ~Qt::ItemIsDragEnabled;
        }
        return result;
    }

    QStringList mimeTypes() const override {
        return {QString::fromLatin1(kResourcePathMimeType), QStringLiteral("text/uri-list")};
    }

    QMimeData* mimeData(const QModelIndexList& indexes) const override {
        auto* mime = new QMimeData;
        for (const QModelIndex& index : indexes) {
            const QString path = filePath(index);
            if (!QFileInfo(path).isFile()) continue;
            mime->setData(kResourcePathMimeType, path.toUtf8());
            mime->setUrls({QUrl::fromLocalFile(path)});
            mime->setText(path);
            break;
        }
        return mime;
    }

    Qt::DropActions supportedDragActions() const override { return Qt::CopyAction; }

private:
    QSet<QString> atlasSourceFiles_;
    mutable QHash<QString, QIcon> atlasIconCache_;
};

// Sorts folders before files, then by name. QFileSystemModel interleaves both kinds in
// its own name sort, which makes the asset tree hard to scan.
class ResourceSortProxyModel : public QSortFilterProxyModel {
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;

protected:
    bool lessThan(const QModelIndex& left, const QModelIndex& right) const override {
        auto* fsModel = qobject_cast<QFileSystemModel*>(sourceModel());
        if (!fsModel) return QSortFilterProxyModel::lessThan(left, right);
        const bool leftIsDir = fsModel->isDir(left);
        const bool rightIsDir = fsModel->isDir(right);
        if (leftIsDir != rightIsDir) return leftIsDir;
        return QSortFilterProxyModel::lessThan(left, right);
    }
};

} // namespace

ResourcePanel::ResourcePanel(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    auto* topBar = new QHBoxLayout();
    topBar->setContentsMargins(0, 0, 0, 0);
    topBar->setSpacing(4);

    rootLabel_ = new QLabel(QStringLiteral("未绑定工程目录"), this);
    rootLabel_->setStyleSheet(QStringLiteral("color: #9aa0ab; font-size: 11px;"));
    topBar->addWidget(rootLabel_, 1);

    auto* btnChangeRoot = new QPushButton(QStringLiteral("目录…"), this);
    btnChangeRoot->setFixedHeight(22);
    connect(btnChangeRoot, &QPushButton::clicked, this, &ResourcePanel::changeWorkspaceRequested);
    topBar->addWidget(btnChangeRoot);
    layout->addLayout(topBar);

    filterEdit_ = new QLineEdit(this);
    filterEdit_->setPlaceholderText(QStringLiteral("过滤文件名 (.csd / .png / .plist)..."));
    filterEdit_->setClearButtonEnabled(true);
    layout->addWidget(filterEdit_);

    fsModel_ = new ResourceFileSystemModel(this);
    fsModel_->setNameFilters({
        QStringLiteral("*.csd"),
        QStringLiteral("*.csi"),
        QStringLiteral("*.png"),
        QStringLiteral("*.jpg"),
        QStringLiteral("*.plist"),
        QStringLiteral("*.fnt"),
        QStringLiteral("*.ttf"),
    });
    fsModel_->setNameFilterDisables(false);

    proxyModel_ = new ResourceSortProxyModel(this);
    proxyModel_->setSourceModel(fsModel_);
    proxyModel_->setRecursiveFilteringEnabled(true);
    proxyModel_->setFilterCaseSensitivity(Qt::CaseInsensitive);
    proxyModel_->setFilterKeyColumn(0);
    proxyModel_->setSortCaseSensitivity(Qt::CaseInsensitive);
    proxyModel_->setSortLocaleAware(true);

    treeView_ = new QTreeView(this);
    treeView_->setModel(proxyModel_);
    treeView_->setHeaderHidden(true);
    treeView_->setSortingEnabled(true);
    treeView_->sortByColumn(0, Qt::AscendingOrder);
    treeView_->setUniformRowHeights(true);
    treeView_->setIndentation(14);
    treeView_->setAnimated(false);
    treeView_->setDragEnabled(true);
    treeView_->setDragDropMode(QAbstractItemView::DragOnly);
    treeView_->setDefaultDropAction(Qt::CopyAction);
    for (int col = 1; col < 4; ++col) {
        treeView_->setColumnHidden(col, true);
    }
    layout->addWidget(treeView_, 1);

    // Compact asset preview bar at bottom (shows image dimensions/thumbnail or CSD path)
    auto* previewBox = new QWidget(this);
    previewBox->setFixedHeight(48);
    auto* prevLayout = new QHBoxLayout(previewBox);
    prevLayout->setContentsMargins(4, 2, 4, 2);
    prevLayout->setSpacing(8);

    previewThumb_ = new QLabel(previewBox);
    previewThumb_->setFixedSize(40, 40);
    previewThumb_->setAlignment(Qt::AlignCenter);
    previewThumb_->setStyleSheet(QStringLiteral("background: #1a1b1f; border: 1px solid #383a42; border-radius: 3px;"));
    prevLayout->addWidget(previewThumb_);

    previewMeta_ = new QLabel(QStringLiteral("双击 .csd / .csi 打开"), previewBox);
    previewMeta_->setWordWrap(true);
    previewMeta_->setStyleSheet(QStringLiteral("color: #9aa0ab; font-size: 11px;"));
    prevLayout->addWidget(previewMeta_, 1);
    layout->addWidget(previewBox);

    connect(filterEdit_, &QLineEdit::textChanged, proxyModel_, &QSortFilterProxyModel::setFilterFixedString);

    connect(treeView_->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex& current, const QModelIndex& /*previous*/) {
                if (!current.isValid()) return;
                const QModelIndex srcIdx = proxyModel_->mapToSource(current);
                updatePreviewForPath(fsModel_->filePath(srcIdx));
            });

    treeView_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(treeView_, &QTreeView::customContextMenuRequested, this,
            &ResourcePanel::showContextMenu);

    connect(treeView_, &QTreeView::doubleClicked, this,
            [this](const QModelIndex& index) {
                if (!index.isValid()) return;
                const QModelIndex srcIdx = proxyModel_->mapToSource(index);
                const QString path = fsModel_->filePath(srcIdx);
                if (path.endsWith(QLatin1String(".csd"), Qt::CaseInsensitive)) {
                    emit csdFileActivated(path);
                } else if (path.endsWith(QLatin1String(".csi"), Qt::CaseInsensitive)) {
                    emit csiFileActivated(path);
                } else if (path.endsWith(QLatin1String(".png"), Qt::CaseInsensitive) ||
                           path.endsWith(QLatin1String(".jpg"), Qt::CaseInsensitive) ||
                           path.endsWith(QLatin1String(".jpeg"), Qt::CaseInsensitive) ||
                           path.endsWith(QLatin1String(".bmp"), Qt::CaseInsensitive) ||
                           path.endsWith(QLatin1String(".webp"), Qt::CaseInsensitive) ||
                           path.endsWith(QLatin1String(".tiff"), Qt::CaseInsensitive)) {
                    showImagePreview(path, this);
                }
            });
}

void ResourcePanel::showContextMenu(const QPoint& pos) {
    const QModelIndex proxyIndex = treeView_->indexAt(pos);
    QString targetPath;
    if (proxyIndex.isValid()) {
        treeView_->setCurrentIndex(proxyIndex);
        targetPath = fsModel_->filePath(proxyModel_->mapToSource(proxyIndex));
    }
    const QFileInfo targetInfo(targetPath);
    const bool hasTarget = !targetPath.isEmpty() && targetInfo.exists();
    const bool isDirectory = hasTarget && targetInfo.isDir();
    const QString targetDir = isDirectory
                                  ? targetInfo.absoluteFilePath()
                                  : (hasTarget ? targetInfo.absolutePath() : rootPath_);
    const bool targetIsRoot = !targetDir.isEmpty() &&
        QFileInfo(targetDir).absoluteFilePath() == QFileInfo(rootPath_).absoluteFilePath();

    QMenu menu(this);
    QMenu* newFileMenu = menu.addMenu(QStringLiteral("新建文件 (New File)"));
    newFileMenu->addAction(QStringLiteral("场景 (Scene)…"), this,
                           [this, targetDir]() { emit newFileRequested(targetDir, QStringLiteral("Scene")); });
    newFileMenu->addAction(QStringLiteral("图层 (Layer)…"), this,
                           [this, targetDir]() { emit newFileRequested(targetDir, QStringLiteral("Layer")); });
    newFileMenu->addAction(QStringLiteral("节点 (Node)…"), this,
                           [this, targetDir]() { emit newFileRequested(targetDir, QStringLiteral("Node")); });
    newFileMenu->addAction(QStringLiteral("图集 (SpriteSheet / .csi)…"), this,
                           [this, targetDir]() { emit newFileRequested(targetDir, QStringLiteral("SpriteSheet")); });
    newFileMenu->setEnabled(!targetDir.isEmpty() && QFileInfo(targetDir).isDir());

    QAction* actNewFolder = menu.addAction(QStringLiteral("新建文件夹 (New Folder)…"), this,
                                           [this, targetDir]() { createFolder(targetDir); });
    actNewFolder->setEnabled(!targetDir.isEmpty() && QFileInfo(targetDir).isDir());

    QAction* actImport = menu.addAction(QStringLiteral("导入资源 (Import Resources)…"), this,
                                        [this, targetDir]() { importResources(targetDir); });
    actImport->setEnabled(!targetDir.isEmpty() && QFileInfo(targetDir).isDir());

    menu.addSeparator();
    QAction* actRefresh = menu.addAction(QStringLiteral("刷新 (Refresh)"), this, &ResourcePanel::refresh);
    actRefresh->setEnabled(!rootPath_.isEmpty());

    menu.addSeparator();
    QAction* actRename = menu.addAction(QStringLiteral("重命名 (Rename)…"), this,
                                        [this, targetPath]() { emit renameRequested(targetPath); });
    actRename->setEnabled(hasTarget && !targetIsRoot);
    QAction* actDelete = menu.addAction(QStringLiteral("删除 (Delete)"), this,
                                        [this, targetPath]() { emit deleteRequested(targetPath); });
    actDelete->setEnabled(hasTarget && !targetIsRoot);

    menu.addSeparator();
    QAction* actReveal = menu.addAction(QStringLiteral("打开所在文件夹 (Open Containing Folder)"),
                                        this, [this, targetPath]() { revealInFinder(targetPath); });
    actReveal->setEnabled(hasTarget);

    menu.exec(treeView_->viewport()->mapToGlobal(pos));
}

void ResourcePanel::createFolder(const QString& targetDir) {
    bool ok = false;
    QString name = QInputDialog::getText(this, QStringLiteral("新建文件夹"),
                                         QStringLiteral("文件夹名称："), QLineEdit::Normal,
                                         QStringLiteral("New Folder"), &ok);
    if (!ok) return;
    name = name.trimmed();
    if (name.isEmpty() || name.contains('/') || name.contains('\\')) {
        QMessageBox::warning(this, QStringLiteral("新建文件夹"),
                             QStringLiteral("文件夹名称不能为空，也不能包含路径分隔符。"));
        return;
    }
    const QDir dir(targetDir);
    if (!dir.mkdir(name)) {
        QMessageBox::warning(this, QStringLiteral("新建文件夹"),
                             QStringLiteral("无法创建文件夹：%1").arg(QDir::toNativeSeparators(dir.filePath(name))));
        return;
    }
    emit statusMessage(QStringLiteral("已新建文件夹：%1")
                           .arg(QDir::toNativeSeparators(dir.filePath(name))));
}

void ResourcePanel::importResources(const QString& targetDir) {
    const QStringList files = QFileDialog::getOpenFileNames(
        this, QStringLiteral("导入资源"), targetDir,
        QStringLiteral("支持资源 (*.png *.jpg *.jpeg *.plist *.fnt *.ttf *.csd *.csi);;所有文件 (*)"));
    if (files.isEmpty()) return;

    int imported = 0;
    int skipped = 0;
    for (const QString& source : files) {
        const QFileInfo srcInfo(source);
        const QString destination = QDir(targetDir).filePath(srcInfo.fileName());
        if (QFileInfo::exists(destination)) {
            const auto answer = QMessageBox::question(
                this, QStringLiteral("文件已存在"),
                QStringLiteral("%1 已存在，是否覆盖？").arg(srcInfo.fileName()));
            if (answer != QMessageBox::Yes) {
                ++skipped;
                continue;
            }
            QFile::remove(destination);
        }
        if (!QFile::copy(source, destination)) {
            QMessageBox::warning(this, QStringLiteral("导入失败"),
                                 QStringLiteral("无法复制：%1").arg(QDir::toNativeSeparators(source)));
            ++skipped;
            continue;
        }
        ++imported;
    }
    emit statusMessage(QStringLiteral("已导入 %1 个资源到 %2%3")
                           .arg(imported, 0)
                           .arg(QDir::toNativeSeparators(targetDir))
                           .arg(skipped > 0 ? QStringLiteral("（跳过 %1 个）").arg(skipped) : QString()));
}

void ResourcePanel::revealInFinder(const QString& path) {
    const QFileInfo info(path);
    if (!info.exists()) return;
    const QString directory = info.isDir() ? info.absoluteFilePath() : info.absolutePath();
    QDesktopServices::openUrl(QUrl::fromLocalFile(directory));
}

void ResourcePanel::refresh() {
    if (rootPath_.isEmpty()) return;
    const QString root = rootPath_;
    fsModel_->setRootPath(QString());
    const QModelIndex srcRoot = fsModel_->setRootPath(root);
    treeView_->setRootIndex(proxyModel_->mapFromSource(srcRoot));
    refreshAtlasMarkers();
    emit statusMessage(QStringLiteral("已刷新资源目录：%1").arg(QDir::toNativeSeparators(root)));
}

void ResourcePanel::refreshAtlasMarkers() {
    QSet<QString> files;
    if (!rootPath_.isEmpty()) {
        for (const QString& path : collectAtlasSourceFiles(rootPath_)) {
            files.insert(normalizedFilePath(path));
        }
    }
    static_cast<ResourceFileSystemModel*>(fsModel_)->setAtlasSourceFiles(std::move(files));
    treeView_->viewport()->update();
}

void ResourcePanel::setRootPath(const QString& rootDir) {
    rootPath_ = rootDir;
    QDir dir(rootDir);
    if (!dir.exists()) {
        rootLabel_->setText(QStringLiteral("未找到目录: %1").arg(rootDir));
        return;
    }
    rootLabel_->setText(dir.dirName() + QStringLiteral(" (") + rootDir + QStringLiteral(")"));
    rootLabel_->setToolTip(rootDir);

    const QModelIndex srcRoot = fsModel_->setRootPath(rootDir);
    treeView_->setRootIndex(proxyModel_->mapFromSource(srcRoot));
    refreshAtlasMarkers();
}

void ResourcePanel::updatePreviewForPath(const QString& filePath) {
    QFileInfo fi(filePath);
    if (!fi.exists() || fi.isDir()) {
        previewThumb_->clear();
        previewMeta_->setText(fi.fileName());
        return;
    }

    const QString ext = fi.suffix().toLower();
    if (ext == QLatin1String("png") || ext == QLatin1String("jpg")) {
        QPixmap pm(filePath);
        if (!pm.isNull()) {
            previewThumb_->setPixmap(pm.scaled(38, 38, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            previewMeta_->setText(QStringLiteral("%1\n%2 × %3 px  (%4 KB)")
                                      .arg(fi.fileName())
                                      .arg(pm.width())
                                      .arg(pm.height())
                                      .arg((fi.size() + 1023) / 1024));
            return;
        }
    }

    previewThumb_->clear();
    previewThumb_->setText(ext.toUpper());
    previewMeta_->setText(QStringLiteral("%1\n%2 KB").arg(fi.fileName()).arg((fi.size() + 1023) / 1024));
}

} // namespace csdstudio::app
