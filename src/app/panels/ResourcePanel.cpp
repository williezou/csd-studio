#include "app/panels/ResourcePanel.h"

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImageReader>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>

namespace csdstudio::app {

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

    fsModel_ = new QFileSystemModel(this);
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

    proxyModel_ = new QSortFilterProxyModel(this);
    proxyModel_->setSourceModel(fsModel_);
    proxyModel_->setRecursiveFilteringEnabled(true);
    proxyModel_->setFilterCaseSensitivity(Qt::CaseInsensitive);
    proxyModel_->setFilterKeyColumn(0);

    treeView_ = new QTreeView(this);
    treeView_->setModel(proxyModel_);
    treeView_->setHeaderHidden(true);
    treeView_->setUniformRowHeights(true);
    treeView_->setIndentation(14);
    treeView_->setAnimated(false);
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

    previewMeta_ = new QLabel(QStringLiteral("双击 .csd 在中央标签页打开"), previewBox);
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

    connect(treeView_, &QTreeView::doubleClicked, this,
            [this](const QModelIndex& index) {
                if (!index.isValid()) return;
                const QModelIndex srcIdx = proxyModel_->mapToSource(index);
                const QString path = fsModel_->filePath(srcIdx);
                if (path.endsWith(QLatin1String(".csd"), Qt::CaseInsensitive)) {
                    emit csdFileActivated(path);
                }
            });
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
