#include "app/atlas/PlistFramePickerDialog.h"

#include <QComboBox>
#include <QDir>
#include <QDirIterator>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>

#include "core/workspace/WorkspacePaths.h"

namespace csdstudio::app {

using renderer::loadPlistAtlas;
using renderer::PlistAtlas;
using renderer::PlistFrame;
using renderer::plistHasFrames;
using renderer::reconstructPlistFrame;

namespace {

constexpr int kThumbSize = 28;
constexpr int kPreviewMaxW = 360;
constexpr int kPreviewMaxH = 300;

} // namespace

PlistFramePickerDialog::PlistFramePickerDialog(const core::WorkspacePaths& paths,
                                               const QString& initialPlistPath,
                                               const QString& initialFrameName,
                                               QWidget* parent)
    : QDialog(parent), paths_(paths) {
    setWindowTitle(QStringLiteral("选择图集子图"));
    resize(820, 560);
    buildUi();
    discoverPlists();

    QString initialAbs;
    if (!initialPlistPath.isEmpty()) {
        if (QFileInfo(initialPlistPath).isAbsolute() && QFileInfo::exists(initialPlistPath)) {
            initialAbs = initialPlistPath;
        } else {
            const auto resolved = paths_.resolveAsset(initialPlistPath.toStdString());
            if (!resolved.empty()) {
                initialAbs = QString::fromStdString(resolved.string());
            } else {
                const QString rel = QDir::cleanPath(initialPlistPath);
                for (const auto& root : {paths_.csdRoot(), paths_.csbRoot()}) {
                    if (root.empty()) continue;
                    const QString candidate = QDir(QString::fromStdString(root.string())).filePath(rel);
                    if (QFileInfo::exists(candidate)) {
                        initialAbs = candidate;
                        break;
                    }
                }
            }
        }
    }

    if (!initialAbs.isEmpty()) {
        const QString canonical = QFileInfo(initialAbs).canonicalFilePath();
        int index = plistCombo_->findData(canonical);
        if (index < 0) index = plistCombo_->findData(initialAbs);
        if (index < 0) {
            // Item 0 is the "请选择图集 plist…" placeholder, so append after it.
            plistCombo_->insertItem(
                1, QString::fromStdString(paths_.toRelativeAssetPath(initialAbs.toStdString())),
                canonical);
            index = 1;
        }
        loading_ = true;
        plistCombo_->setCurrentIndex(index);
        loading_ = false;
        loadPlist(plistCombo_->itemData(index).toString(), initialFrameName);
    } else if (plistCombo_->count() > 0) {
        loading_ = true;
        plistCombo_->setCurrentIndex(0); // 占位项
        loading_ = false;
    }
    if (plistAbsPath_.isEmpty()) {
        status_->setText(QStringLiteral("请选择图集 plist，或在左侧列表中选择子图。"));
    }
}

QString PlistFramePickerDialog::frameName() const {
    const auto* item = frameTable_->currentItem();
    if (!item) return {};
    const int row = item->row();
    const auto* nameItem = frameTable_->item(row, 0);
    QString name = nameItem ? nameItem->data(Qt::UserRole).toString() : QString();
    name.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return name;
}

void PlistFramePickerDialog::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(8);

    auto* topForm = new QFormLayout();
    topForm->setContentsMargins(0, 0, 0, 0);
    topForm->setSpacing(6);

    auto* plistRow = new QWidget(this);
    auto* plistLayout = new QHBoxLayout(plistRow);
    plistLayout->setContentsMargins(0, 0, 0, 0);
    plistLayout->setSpacing(6);

    plistCombo_ = new QComboBox(plistRow);
    plistCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    plistCombo_->setMinimumContentsLength(36);
    connect(plistCombo_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (loading_ || index < 0) return;
        const QString absolutePath = plistCombo_->itemData(index).toString();
        if (absolutePath.isEmpty()) return; // 占位项“请选择图集 plist…”
        loadPlist(absolutePath, QString());
    });
    plistLayout->addWidget(plistCombo_, 1);

    auto* btnBrowse = new QPushButton(QStringLiteral("浏览…"), plistRow);
    connect(btnBrowse, &QPushButton::clicked, this, [this]() {
        const QString startDir = !paths_.csbRoot().empty()
                                     ? QString::fromStdString(paths_.csbRoot().string())
                                     : QString::fromStdString(paths_.csdRoot().string());
        const QString chosen = QFileDialog::getOpenFileName(
            this, QStringLiteral("选择图集 plist"), startDir,
            QStringLiteral("图集 plist (*.plist)"));
        if (chosen.isEmpty()) return;
        const QString relative =
            QString::fromStdString(paths_.toRelativeAssetPath(chosen.toStdString()));
        if (QFileInfo(relative).isAbsolute()) {
            QMessageBox::warning(this, QStringLiteral("选择图集 plist"),
                                 QStringLiteral("请选择工程 cocosstudio 或 res 目录内的图集 plist。"));
            return;
        }
        const QString canonical = QFileInfo(chosen).canonicalFilePath();
        int index = plistCombo_->findData(canonical);
        if (index < 0) {
            loading_ = true;
            plistCombo_->insertItem(1, relative, canonical); // 保留索引 0 的占位项
            index = 1;
            loading_ = false;
        }
        plistCombo_->setCurrentIndex(index);
        loadPlist(canonical, QString());
    });
    plistLayout->addWidget(btnBrowse);
    topForm->addRow(QStringLiteral("图集 plist"), plistRow);

    filterEdit_ = new QLineEdit(this);
    filterEdit_->setPlaceholderText(QStringLiteral("过滤子图名称…"));
    filterEdit_->setClearButtonEnabled(true);
    connect(filterEdit_, &QLineEdit::textChanged, this, [this](const QString&) {
        refreshFrameList();
    });
    topForm->addRow(QStringLiteral("过滤"), filterEdit_);
    root->addLayout(topForm);

    auto* splitter = new QSplitter(Qt::Horizontal, this);

    frameTable_ = new QTableWidget(splitter);
    frameTable_->setColumnCount(2);
    frameTable_->setHorizontalHeaderLabels({QStringLiteral("子图"), QStringLiteral("尺寸")});
    frameTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    frameTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    frameTable_->verticalHeader()->setVisible(false);
    frameTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    frameTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    frameTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    frameTable_->setIconSize(QSize(kThumbSize, kThumbSize));
    frameTable_->setShowGrid(false);
    connect(frameTable_, &QTableWidget::itemSelectionChanged, this, [this]() {
        updatePreview();
    });
    connect(frameTable_, &QTableWidget::cellDoubleClicked, this, [this](int, int) {
        acceptIfFrameSelected();
    });
    splitter->addWidget(frameTable_);

    auto* previewPane = new QWidget(splitter);
    auto* previewLayout = new QVBoxLayout(previewPane);
    previewLayout->setContentsMargins(8, 0, 0, 0);
    previewLayout->setSpacing(6);

    preview_ = new QLabel(previewPane);
    preview_->setAlignment(Qt::AlignCenter);
    preview_->setMinimumSize(kPreviewMaxW, 220);
    preview_->setStyleSheet(QStringLiteral(
        "background: #1a1b1f; border: 1px solid #383a42; border-radius: 4px;"));
    previewLayout->addWidget(preview_, 1);

    previewInfo_ = new QLabel(QStringLiteral("选择左侧子图查看预览"), previewPane);
    previewInfo_->setWordWrap(true);
    previewInfo_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    previewInfo_->setStyleSheet(QStringLiteral("color: #9aa0ab; font-size: 11px;"));
    previewLayout->addWidget(previewInfo_);

    splitter->addWidget(previewPane);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    root->addWidget(splitter, 1);

    status_ = new QLabel(this);
    status_->setWordWrap(true);
    status_->setStyleSheet(QStringLiteral("color: #9aa0ab; font-size: 11px;"));
    root->addWidget(status_);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    okButton_ = buttons->button(QDialogButtonBox::Ok);
    okButton_->setText(QStringLiteral("确定"));
    okButton_->setEnabled(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

void PlistFramePickerDialog::discoverPlists() {
    QHash<QString, QString> byRelative;
    for (const auto& root : {paths_.csdRoot(), paths_.csbRoot()}) {
        if (root.empty()) continue;
        QDirIterator it(QString::fromStdString(root.string()), {QStringLiteral("*.plist")},
                        QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString file = it.next();
            const QString rel = QString::fromStdString(paths_.toRelativeAssetPath(file.toStdString()));
            const QString key = rel.isEmpty() ? file : rel;
            if (!byRelative.contains(key)) {
                byRelative.insert(key, QFileInfo(file).canonicalFilePath());
            }
        }
    }

    QStringList names = byRelative.keys();
    names.sort(Qt::CaseInsensitive);
    loading_ = true;
    plistCombo_->clear();
    plistCombo_->addItem(QStringLiteral("请选择图集 plist…"), QString());
    for (const QString& name : names) {
        const QString absolute = byRelative.value(name);
        // Only list real atlases; config/Info plists have no frames section.
        if (!plistHasFrames(absolute)) continue;
        plistCombo_->addItem(name, absolute);
    }
    loading_ = false;
}

void PlistFramePickerDialog::loadPlist(const QString& absolutePath, const QString& preferredFrame) {
    atlas_ = PlistAtlas{};
    thumbnailCache_.clear();
    visibleFrames_.clear();
    plistAbsPath_ = absolutePath;
    plistRelPath_ = QString::fromStdString(paths_.toRelativeAssetPath(absolutePath.toStdString()));

    QString error;
    if (!loadPlistAtlas(absolutePath, &atlas_, &error)) {
        frameTable_->setRowCount(0);
        preview_->clear();
        preview_->setText(QStringLiteral("无法加载图集"));
        previewInfo_->setText(error);
        okButton_->setEnabled(false);
        status_->setText(error);
        return;
    }

    QStringList info;
    info << QStringLiteral("共 %1 个子图").arg(atlas_.frames.size());
    if (!atlas_.image.isNull()) {
        info << QStringLiteral("纹理 %1 × %2").arg(atlas_.image.width()).arg(atlas_.image.height());
    } else {
        info << QStringLiteral("⚠ 找不到纹理图：%1")
                    .arg(atlas_.textureFileName.isEmpty()
                             ? QFileInfo(absolutePath).completeBaseName() + QStringLiteral(".png")
                             : atlas_.textureFileName);
    }
    status_->setText(info.join(QStringLiteral(" · ")));

    refreshFrameList(preferredFrame);
    if (!preferredFrame.isEmpty()) {
        for (int row = 0; row < frameTable_->rowCount(); ++row) {
            const auto* item = frameTable_->item(row, 0);
            if (item && item->data(Qt::UserRole).toString() == preferredFrame) {
                frameTable_->selectRow(row);
                frameTable_->scrollToItem(item);
                break;
            }
        }
    }
    if (frameTable_->rowCount() > 0 && frameTable_->currentRow() < 0) {
        frameTable_->selectRow(0);
    }
    updatePreview();
}

void PlistFramePickerDialog::refreshFrameList(const QString& preferredFrame) {
    QString keep;
    if (!preferredFrame.isEmpty()) {
        keep = preferredFrame;
    } else {
        keep = frameName();
    }

    const QString filter = filterEdit_ ? filterEdit_->text().trimmed() : QString();
    frameTable_->setRowCount(0);
    visibleFrames_.clear();

    for (int i = 0; i < atlas_.frames.size(); ++i) {
        const PlistFrame& frame = atlas_.frames[i];
        if (!filter.isEmpty() && !frame.name.contains(filter, Qt::CaseInsensitive)) continue;

        const int row = frameTable_->rowCount();
        frameTable_->insertRow(row);
        visibleFrames_.push_back(i);

        if (!thumbnailCache_.contains(frame.name)) {
            const QImage image = reconstructPlistFrame(atlas_, frame);
            thumbnailCache_.insert(
                frame.name,
                image.isNull()
                    ? QPixmap()
                    : QPixmap::fromImage(image).scaled(kThumbSize, kThumbSize,
                                                       Qt::KeepAspectRatio,
                                                       Qt::SmoothTransformation));
        }

        auto* nameItem = new QTableWidgetItem(thumbnailCache_.value(frame.name), frame.name);
        nameItem->setData(Qt::UserRole, frame.name);
        nameItem->setToolTip(frame.name);
        auto* sizeItem = new QTableWidgetItem(
            QStringLiteral("%1 × %2").arg(frame.sourceSize.width()).arg(frame.sourceSize.height()));
        sizeItem->setTextAlignment(Qt::AlignCenter);
        frameTable_->setItem(row, 0, nameItem);
        frameTable_->setItem(row, 1, sizeItem);
    }

    if (!keep.isEmpty()) {
        for (int row = 0; row < frameTable_->rowCount(); ++row) {
            const auto* item = frameTable_->item(row, 0);
            if (item && item->data(Qt::UserRole).toString() == keep) {
                frameTable_->selectRow(row);
                frameTable_->scrollToItem(item);
                break;
            }
        }
    }
    if (frameTable_->currentRow() < 0 && frameTable_->rowCount() > 0) {
        frameTable_->selectRow(0);
    }
    updatePreview();
}

void PlistFramePickerDialog::updatePreview() {
    const auto* item = frameTable_->currentItem();
    const int row = item ? item->row() : -1;
    if (row < 0 || row >= visibleFrames_.size()) {
        preview_->clear();
        preview_->setText(QStringLiteral("请选择子图"));
        previewInfo_->setText(QStringLiteral("选择左侧子图查看预览"));
        okButton_->setEnabled(false);
        return;
    }

    const int frameIndex = visibleFrames_[row];
    if (frameIndex < 0 || frameIndex >= atlas_.frames.size()) return;
    const PlistFrame& frame = atlas_.frames[frameIndex];

    const QImage image = reconstructPlistFrame(atlas_, frame);
    if (image.isNull()) {
        preview_->clear();
        preview_->setText(atlas_.image.isNull() ? QStringLiteral("缺少纹理图")
                                                : QStringLiteral("无法重建该子图"));
    } else {
        preview_->setPixmap(QPixmap::fromImage(image).scaled(
            kPreviewMaxW, kPreviewMaxH, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }

    QStringList lines;
    lines << QStringLiteral("名称：%1").arg(frame.name);
    lines << QStringLiteral("原始尺寸：%1 × %2")
                 .arg(frame.sourceSize.width())
                 .arg(frame.sourceSize.height());
    lines << QStringLiteral("图集区域：%1, %2  %3 × %4")
                 .arg(frame.rect.x())
                 .arg(frame.rect.y())
                 .arg(frame.rect.width())
                 .arg(frame.rect.height());
    if (frame.rotated) lines << QStringLiteral("已旋转 90°");
    if (frame.offset != QPoint(0, 0)) {
        lines << QStringLiteral("偏移：%1, %2").arg(frame.offset.x()).arg(frame.offset.y());
    }
    previewInfo_->setText(lines.join(QStringLiteral("\n")));
    okButton_->setEnabled(true);
}

void PlistFramePickerDialog::acceptIfFrameSelected() {
    if (!frameName().isEmpty()) accept();
}

} // namespace csdstudio::app
