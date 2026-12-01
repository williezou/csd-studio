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

#include "app/CsdFileType.h"
#include "app/DragDrop.h"
#include "app/ImageViewerDialog.h"
#include "app/ResourceAudit.h"
#include "core/scene/SceneModel.h"

namespace csdstudio::app {

namespace {

QString normalizedFilePath(const QString& path) {
    const QString canonical = QFileInfo(path).canonicalFilePath();
    return canonical.isEmpty() ? QDir::cleanPath(QFileInfo(path).absoluteFilePath()) : canonical;
}

// File icon with a colored dot in its top-left corner. Used for the orange "packed
// into a .csi atlas" marker and the Scene/Layer/Node type dot on .csd files.
QIcon iconWithCornerDot(const QIcon& base, const QColor& dotColor) {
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
    painter.setBrush(dotColor);
    painter.drawEllipse(QPointF(2.5 * kDpr, 2.5 * kDpr), 1.6 * kDpr, 1.6 * kDpr);
    painter.end();

    QIcon icon = base;
    icon.addPixmap(pm);
    return icon;
}

QIcon iconWithAtlasDot(const QIcon& base) {
    return iconWithCornerDot(base, QColor(255, 149, 0)); // orange
}

QColor csdTypeColor(CsdFileType type) {
    switch (type) {
    case CsdFileType::Scene:
        return QColor(79, 140, 255); // blue
    case CsdFileType::Layer:
        return QColor(255, 183, 77); // amber
    case CsdFileType::Node:
        return QColor(129, 199, 132); // green
    case CsdFileType::Unknown:
        break;
    }
    return QColor(150, 156, 168); // gray
}

constexpr int kResourceThumbnailSide = 16;

bool isPreviewImageFile(const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QLatin1String("png") || suffix == QLatin1String("jpg") ||
           suffix == QLatin1String("jpeg") || suffix == QLatin1String("bmp") ||
           suffix == QLatin1String("webp") || suffix == QLatin1String("tiff");
}

QSize csdRootDesignSize(const QString& path) {
    csdstudio::core::CsdEditorSession session;
    if (!session.loadFromFile(path.toStdString())) return {};
    const auto* root = session.sceneRoot();
    if (!root) return {};
    if (root->size.x > 1.0f && root->size.y > 1.0f) {
        return QSize(qRound(root->size.x), qRound(root->size.y));
    }
    return {};
}

QIcon imageThumbnailIcon(const QString& path) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize sourceSize = reader.size();
    if (!sourceSize.isValid() || sourceSize.isEmpty()) return {};

    constexpr int kDpr = 2;
    const int targetSide = kResourceThumbnailSide * kDpr;
    QSize decodeSize = sourceSize;
    if (decodeSize.width() > targetSide || decodeSize.height() > targetSide) {
        decodeSize = decodeSize.scaled(targetSide, targetSide, Qt::KeepAspectRatio);
    }
    reader.setScaledSize(decodeSize);

    const QImage image = reader.read();
    if (image.isNull()) return {};

    QPixmap pixmap = QPixmap::fromImage(image);
    pixmap.setDevicePixelRatio(kDpr);
    return QIcon(pixmap);
}

// QFileSystemModel only needs to hand out file URLs here. The custom payload lets
// InspectorPanel identify drops that came from this tree without guessing.
class ResourceFileSystemModel : public QFileSystemModel {
public:
    using QFileSystemModel::QFileSystemModel;

    void setAtlasSourceFiles(QSet<QString> files) {
        atlasSourceFiles_ = std::move(files);
        imageIconCache_.clear();
    }

    void clearCaches() {
        csdTypeCache_.clear();
        csdTypeIconCache_.clear();
        imageIconCache_.clear();
    }

    QVariant data(const QModelIndex& index, int role) const override {
        if (index.isValid() && !isDir(index)) {
            const QString path = filePath(index);
            // Stat lazily: most data() calls (sorting, tooltips, text roles) do not
            // need the stamp, and each one would otherwise hit the filesystem.
            qint64 stamp = -1;
            auto stampForPath = [&]() {
                if (stamp < 0) stamp = fileStampForPath(path);
                return stamp;
            };

            if (path.endsWith(QLatin1String(".csd"), Qt::CaseInsensitive)) {
                const CsdFileType type = csdTypeForPath(path, stampForPath());
                if (type != CsdFileType::Unknown) {
                    if (role == Qt::DisplayRole) {
                        const QString base = QFileSystemModel::data(index, role).toString();
                        if (!base.isEmpty()) {
                            return QStringLiteral("%1  [%2]")
                                .arg(base, csdFileTypeName(type));
                        }
                    } else if (role == Qt::DecorationRole) {
                        return csdTypeIcon(
                            QFileSystemModel::data(index, role).value<QIcon>(), type);
                    } else if (role == Qt::ToolTipRole) {
                        const QString base = QFileSystemModel::data(index, role).toString();
                        const QString typeLine =
                            QStringLiteral("CSD 类型: %1").arg(csdFileTypeDisplayName(type));
                        return base.isEmpty() ? typeLine : base + QLatin1Char('\n') + typeLine;
                    }
                }
            }

            if (role == Qt::DecorationRole && isPreviewImageFile(path)) {
                const bool isAtlas = atlasSourceFiles_.contains(normalizedFilePath(path));
                const auto it = imageIconCache_.constFind(path);
                if (it != imageIconCache_.constEnd() && it->stamp == stampForPath() &&
                    it->atlas == isAtlas) {
                    return it->icon;
                }

                QIcon base = imageThumbnailIcon(path);
                if (base.isNull()) {
                    base = QFileSystemModel::data(index, role).value<QIcon>();
                }
                const QIcon icon = isAtlas ? iconWithAtlasDot(base) : base;
                imageIconCache_.insert(path, CachedImageIcon{stampForPath(), isAtlas, icon});
                return icon;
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
    struct CachedCsdType {
        qint64 stamp = -1;
        CsdFileType type = CsdFileType::Unknown;
    };

    struct CachedImageIcon {
        qint64 stamp = -1;
        bool atlas = false;
        QIcon icon;
    };

    qint64 fileStampForPath(const QString& path) const {
        const QFileInfo info(path);
        return info.lastModified().toMSecsSinceEpoch() * 1000003 + info.size();
    }

    CsdFileType csdTypeForPath(const QString& path, qint64 stamp) const {
        const auto it = csdTypeCache_.constFind(path);
        if (it != csdTypeCache_.constEnd() && it->stamp == stamp) return it->type;

        const CsdFileType type = readCsdFileType(path);
        csdTypeCache_.insert(path, CachedCsdType{stamp, type});
        return type;
    }

    QIcon csdTypeIcon(const QIcon& base, CsdFileType type) const {
        // Never cache a dot-only fallback: it would replace every CSD file glyph
        // for that type once the model hands out an empty base icon.
        if (base.isNull()) return iconWithCornerDot(base, csdTypeColor(type));
        const int key = static_cast<int>(type);
        auto it = csdTypeIconCache_.constFind(key);
        if (it == csdTypeIconCache_.constEnd()) {
            it = csdTypeIconCache_.insert(key, iconWithCornerDot(base, csdTypeColor(type)));
        }
        return it.value();
    }

    QSet<QString> atlasSourceFiles_;
    mutable QHash<QString, CachedImageIcon> imageIconCache_;
    mutable QHash<QString, CachedCsdType> csdTypeCache_;
    mutable QHash<int, QIcon> csdTypeIconCache_;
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
        // Compare raw file names instead of DisplayRole: CSD rows decorate their
        // display text with a type tag, and reading it would parse every CSD file
        // during each sort pass.
        const QString l = fsModel->fileName(left);
        const QString r = fsModel->fileName(right);
        if (isSortLocaleAware()) {
            return QString::localeAwareCompare(l, r) < 0;
        }
        return QString::compare(l, r, sortCaseSensitivity()) < 0;
    }
};

} // namespace

ResourcePanel::ResourcePanel(QWidget* parent)
    : QWidget(parent) {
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
    treeView_->setIconSize(QSize(kResourceThumbnailSide, kResourceThumbnailSide));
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

ResourcePanel::~ResourcePanel() = default;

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
    static_cast<ResourceFileSystemModel*>(fsModel_)->clearCaches();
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

    static_cast<ResourceFileSystemModel*>(fsModel_)->clearCaches();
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
    if (ext == QLatin1String("csd")) {
        const CsdFileType type = readCsdFileType(filePath);
        const QSize designSize = csdRootDesignSize(filePath);
        previewThumb_->clear();
        previewThumb_->setText(type == CsdFileType::Unknown
                                   ? QStringLiteral("CSD")
                                   : csdFileTypeName(type).left(1));
        const QString designText =
            designSize.isValid()
                ? QStringLiteral("设计尺寸 %1 × %2")
                      .arg(designSize.width())
                      .arg(designSize.height())
                : QStringLiteral("设计尺寸随所属场景");
        previewMeta_->setText(QStringLiteral("%1\n%2 · %3 · %4 KB")
                                  .arg(fi.fileName(),
                                       type == CsdFileType::Unknown
                                           ? QStringLiteral("未知类型")
                                           : csdFileTypeDisplayName(type),
                                       designText)
                                  .arg((fi.size() + 1023) / 1024));
        return;
    }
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
