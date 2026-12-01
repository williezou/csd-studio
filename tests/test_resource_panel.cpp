// Widget-level regression test for the resource tree: after files change on disk and
// the user hits 刷新, the tree must re-read the directory even if QFileSystemModel's
// watcher missed the change, and expanded folders / selection should survive.

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFrame>
#include <QHelpEvent>
#include <QIcon>
#include <QImage>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QTemporaryDir>
#include <QTreeView>
#include <QUrl>
#include <algorithm>
#include <cstdio>
#include <functional>

#include "app/DragDrop.h"
#include "app/panels/ResourcePanel.h"

namespace {

bool writeFile(const QString& path, const QByteArray& bytes = QByteArray("x")) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    return file.write(bytes) == bytes.size();
}

bool waitFor(const std::function<bool()>& predicate, int timeoutMs = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        if (predicate()) return true;
        QElapsedTimer tick;
        tick.start();
        while (tick.elapsed() < 10) QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
    }
    return predicate();
}

int rowForName(const QAbstractItemModel* model, const QModelIndex& parent, const QString& name) {
    for (int row = 0; row < model->rowCount(parent); ++row) {
        const QModelIndex index = model->index(row, 0, parent);
        if (model->data(index).toString() == name) return row;
    }
    return -1;
}

QString currentName(QTreeView* view) {
    const QModelIndex current = view->currentIndex();
    return current.isValid() ? view->model()->data(current).toString() : QString();
}

QString csiXml(const QString& imagePath) {
    return QStringLiteral(
        "<PlistInfoProjectFile>\n"
        "  <PropertyGroup Name=\"Atlas\" Type=\"Plist\" ID=\"atlas-id\" Version=\"3.10.0.0\" />\n"
        "  <Content ExportType=\"Png\" SortAlgorithm=\"MaxRects\" PicturePadding=\"0\" "
        "AllowRotation=\"False\" AllowAnySize=\"False\" AllowTrim=\"False\" "
        "ctype=\"PlistInfoData\">\n"
        "    <ImageFiles>\n"
        "      <FilePathData Path=\"%1\" />\n"
        "    </ImageFiles>\n"
        "    <MaxSize Width=\"128\" Height=\"128\" />\n"
        "  </Content>\n"
        "</PlistInfoProjectFile>\n")
        .arg(imagePath);
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);

    int failures = 0;
    auto check = [&](bool condition, const char* message) {
        if (condition) return;
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", message);
    };

    QTemporaryDir temp;
    if (!temp.isValid()) {
        std::fprintf(stderr, "FAIL: could not create temp dir\n");
        return 1;
    }
    const QDir root(temp.path());
    check(root.mkpath(QStringLiteral("sub")), "create sub directory");
    check(writeFile(root.filePath(QStringLiteral("a.png"))), "write a.png");
    check(writeFile(root.filePath(QStringLiteral("b.csd"))), "write b.csd");
    check(writeFile(root.filePath(QStringLiteral("b.txt"))), "write b.txt");
    check(writeFile(root.filePath(QStringLiteral("sub/x.png"))), "write sub/x.png");

    csdstudio::app::ResourcePanel panel;
    panel.resize(360, 640);
    panel.show();
    panel.setRootPath(temp.path());

    QTreeView* view = panel.findChild<QTreeView*>();
    check(view != nullptr, "resource tree view exists");
    if (!view) return 1;

    QAbstractItemModel* model = view->model();
    check(model != nullptr, "resource tree has a model");
    if (!model) return 1;

    // .txt must be filtered, the other three entries must show up.
    check(waitFor([&]() { return model->rowCount(view->rootIndex()) == 3; }),
          "initial tree lists three visible entries");
    check(rowForName(model, view->rootIndex(), QStringLiteral("b.txt")) < 0,
          "unfiltered extension stays hidden");
    check(view->isColumnHidden(1) && view->isColumnHidden(2) && view->isColumnHidden(3),
          "size/type/date columns stay hidden");

    // The proxy's existence check must not break the normal name filter.
    auto* filterEdit = panel.findChild<QLineEdit*>();
    check(filterEdit != nullptr, "resource filter edit exists");
    if (filterEdit) {
        filterEdit->setText(QStringLiteral("b.csd"));
        check(waitFor([&]() { return model->rowCount(view->rootIndex()) == 1; }),
              "text filter narrows the tree");
        filterEdit->clear();
        check(waitFor([&]() { return model->rowCount(view->rootIndex()) == 3; }),
              "clearing the filter restores all rows");
    }
    check(view->selectionMode() == QAbstractItemView::ExtendedSelection,
          "resource tree supports multi-selection");

    // A multi-selection drag must expose every file through text/uri-list while the
    // single-path custom format keeps the first item for one-resource drop targets.
    const int aRow = rowForName(model, view->rootIndex(), QStringLiteral("a.png"));
    const int csdRow = rowForName(model, view->rootIndex(), QStringLiteral("b.csd"));
    check(aRow >= 0 && csdRow >= 0, "drag fixture files are listed");
    if (aRow >= 0 && csdRow >= 0) {
        const QModelIndex aIndex = model->index(aRow, 0, view->rootIndex());
        const QModelIndex csdIndex = model->index(csdRow, 0, view->rootIndex());
        view->selectionModel()->select(aIndex, QItemSelectionModel::ClearAndSelect |
                                                   QItemSelectionModel::Rows);
        view->selectionModel()->select(csdIndex, QItemSelectionModel::Select |
                                                      QItemSelectionModel::Rows);
        QMimeData* mime = model->mimeData({aIndex, csdIndex});
        check(mime != nullptr, "multi-selection produces mime data");
        if (mime) {
            QStringList dropped;
            for (const QUrl& url : mime->urls()) {
                if (url.isLocalFile()) dropped.append(url.toLocalFile());
            }
            check(dropped.size() == 2, "mime data contains both selected files");
            check(dropped.contains(root.filePath(QStringLiteral("a.png"))) &&
                      dropped.contains(root.filePath(QStringLiteral("b.csd"))),
                  "mime data contains the expected file paths");
            const QString customPath =
                QString::fromUtf8(mime->data(QString::fromLatin1(
                    csdstudio::app::kResourcePathMimeType)));
            check(customPath == root.filePath(QStringLiteral("a.png")),
                  "single-path custom format carries the first selected file");
            delete mime;
        }
        view->clearSelection();
        view->setCurrentIndex(csdIndex);
    }

    const int subRow = rowForName(model, view->rootIndex(), QStringLiteral("sub"));
    check(subRow >= 0, "sub folder is listed");
    if (subRow < 0) return 1;
    QModelIndex subIndex = model->index(subRow, 0, view->rootIndex());
    view->expand(subIndex);
    check(view->isExpanded(subIndex), "expanded folder is tracked");

    const int bRow = rowForName(model, view->rootIndex(), QStringLiteral("b.csd"));
    if (bRow >= 0) view->setCurrentIndex(model->index(bRow, 0, view->rootIndex()));
    check(currentName(view) == QStringLiteral("b.csd"), "selection is tracked");

    // Simulate changes the watcher may or may not deliver, then refresh immediately.
    check(QFile::remove(root.filePath(QStringLiteral("a.png"))), "delete a.png");
    check(writeFile(root.filePath(QStringLiteral("c.png"))), "write c.png");
    panel.refresh();

    check(waitFor([&]() {
        const QModelIndex rootIdx = view->rootIndex();
        return view->model()->rowCount(rootIdx) == 3 &&
               rowForName(view->model(), rootIdx, QStringLiteral("c.png")) >= 0;
    }), "refresh picks up the added file");
    check(rowForName(view->model(), view->rootIndex(), QStringLiteral("a.png")) < 0,
          "refresh drops the deleted file");
    check(view->isColumnHidden(1) && view->isColumnHidden(2) && view->isColumnHidden(3),
          "size/type/date columns stay hidden after refresh");

    const int newSubRow = rowForName(view->model(), view->rootIndex(), QStringLiteral("sub"));
    check(newSubRow >= 0, "sub folder still listed after refresh");
    check(waitFor([&]() {
        QAbstractItemModel* current = view->model();
        const int row = rowForName(current, view->rootIndex(), QStringLiteral("sub"));
        if (row < 0) return false;
        return view->isExpanded(current->index(row, 0, view->rootIndex()));
    }), "expanded folder keeps its expanded state after refresh");
    check(waitFor([&]() { return currentName(view) == QStringLiteral("b.csd"); }),
          "selection survives refresh");

    // Deleting the currently selected file inside an expanded folder must also
    // disappear after refresh (this exercises the restore path with a dead index).
    const int subRowAfter = rowForName(view->model(), view->rootIndex(), QStringLiteral("sub"));
    check(subRowAfter >= 0, "sub folder available for nested delete test");
    if (subRowAfter >= 0) {
        const QModelIndex subIdx = view->model()->index(subRowAfter, 0, view->rootIndex());
        check(waitFor([&]() { return view->model()->rowCount(subIdx) > 0; }),
              "expanded folder loads its children");
        const int xRow = rowForName(view->model(), subIdx, QStringLiteral("x.png"));
        check(xRow >= 0, "nested image is listed");
        if (xRow >= 0) {
            view->setCurrentIndex(view->model()->index(xRow, 0, subIdx));
            check(QFile::remove(root.filePath(QStringLiteral("sub/x.png"))),
                  "delete selected nested image");
            panel.refresh();
            check(waitFor([&]() {
                QAbstractItemModel* m = view->model();
                const int row = rowForName(m, view->rootIndex(), QStringLiteral("sub"));
                if (row < 0) return false;
                const QModelIndex sub = m->index(row, 0, view->rootIndex());
                return rowForName(m, sub, QStringLiteral("x.png")) < 0;
            }), "refresh drops a deleted selected file inside an expanded folder");
        }
    }

    // Deleting a whole expanded folder must remove it (and its restore entry).
    check(QDir(root.filePath(QStringLiteral("sub"))).removeRecursively(),
          "delete expanded sub folder");
    panel.refresh();
    check(waitFor([&]() {
        return rowForName(view->model(), view->rootIndex(), QStringLiteral("sub")) < 0;
    }), "refresh drops a deleted expanded folder");

    // Atlas-source badge: it must stay legible over a bright, saturated texture corner.
    QTemporaryDir badgeDir;
    check(badgeDir.isValid(), "badge temp dir");
    if (badgeDir.isValid()) {
        QImage texture(32, 32, QImage::Format_ARGB32_Premultiplied);
        texture.fill(QColor(250, 250, 250));
        {
            QPainter painter(&texture);
            painter.fillRect(QRect(0, 0, 16, 16), QColor(255, 149, 0));
            painter.fillRect(QRect(16, 0, 16, 32), QColor(40, 90, 170));
        }
        check(texture.save(badgeDir.filePath(QStringLiteral("a.png")), "PNG"),
              "write badge source texture");
        check(writeFile(badgeDir.filePath(QStringLiteral("atlas.csi")),
                        csiXml(QStringLiteral("a.png")).toUtf8()),
              "write badge atlas project");

        csdstudio::app::ResourcePanel badgePanel;
        badgePanel.resize(280, 200);
        badgePanel.show();
        badgePanel.setRootPath(badgeDir.path());
        badgePanel.refreshAtlasMarkers();
        QTreeView* badgeView = badgePanel.findChild<QTreeView*>();
        check(badgeView != nullptr, "badge tree view exists");
        if (badgeView) {
            check(waitFor([&]() {
                QAbstractItemModel* m = badgeView->model();
                return m && rowForName(m, badgeView->rootIndex(),
                                       QStringLiteral("a.png")) >= 0;
            }), "badge source row is listed");
            const int row =
                rowForName(badgeView->model(), badgeView->rootIndex(), QStringLiteral("a.png"));
            const QString shotPath =
                qEnvironmentVariable("CSDSTUDIO_ATLAS_BADGE_SHOT");
            if (row >= 0) {
                const QModelIndex idx =
                    badgeView->model()->index(row, 0, badgeView->rootIndex());
                const QIcon icon =
                    badgeView->model()->data(idx, Qt::DecorationRole).value<QIcon>();
                const QPixmap pm = icon.pixmap(QSize(64, 64));
                check(!pm.isNull(), "atlas badge icon renders");

                // The list icon is generic; hovering the row must reveal the real
                // pixels (and the atlas explanation) in the enlarged preview.
                const QRect rowRect = badgeView->visualRect(idx);
                check(!rowRect.isEmpty(), "badge row has a hoverable rect");
                if (!rowRect.isEmpty()) {
                    const QPoint pos = rowRect.center();
                    QHelpEvent help(QEvent::ToolTip, pos,
                                    badgeView->viewport()->mapToGlobal(pos));
                    QApplication::sendEvent(badgeView->viewport(), &help);
                    auto* hoverFrame = badgePanel.findChild<QFrame*>(
                        QStringLiteral("resourceHoverPreview"));
                    auto* hoverImage = badgePanel.findChild<QLabel*>(
                        QStringLiteral("resourceHoverImage"));
                    auto* hoverCaption = badgePanel.findChild<QLabel*>(
                        QStringLiteral("resourceHoverCaption"));
                    check(hoverFrame && hoverFrame->isVisible(),
                          "image hover shows the enlarged preview");
                    check(hoverImage && !hoverImage->pixmap().isNull(),
                          "hover preview displays the real image");
                    check(hoverCaption &&
                              hoverCaption->text().contains(QStringLiteral("图集源图")),
                          "hover caption identifies atlas sources");
                    if (!shotPath.isEmpty() && hoverFrame && hoverFrame->isVisible()) {
                        hoverFrame->grab().save(shotPath + QStringLiteral(".hover.png"));
                    }
                    QEvent leave(QEvent::Leave);
                    QApplication::sendEvent(badgeView->viewport(), &leave);

                    // Primary path: mouse movement schedules the delayed preview.
                    QMouseEvent move(QEvent::MouseMove, QPointF(pos),
                                     QPointF(badgeView->viewport()->mapToGlobal(pos)),
                                     Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                    QApplication::sendEvent(badgeView->viewport(), &move);
                    check(waitFor([&]() { return hoverFrame && hoverFrame->isVisible(); }, 800),
                          "hovering an image row shows the enlarged preview");
                    QApplication::sendEvent(badgeView->viewport(), &leave);
                }

                if (!shotPath.isEmpty() && !pm.isNull()) {
                    pm.save(shotPath);
                    // Also capture the actual in-tree size (16 logical px @2x) so the
                    // marker can be judged at the size users see it.
                    const QPixmap actual = icon.pixmap(QSize(16, 16), 2.0);
                    if (!actual.isNull()) actual.save(shotPath + QStringLiteral(".actual.png"));
                }
            }
            if (!shotPath.isEmpty()) {
                QApplication::processEvents();
                badgePanel.grab().save(shotPath + QStringLiteral(".panel.png"));
            }
        }
    }

    // A full refresh must re-read file contents too, not just directory entries:
    // CSD type badges and atlas markers must follow the new on-disk state, while
    // every image row keeps the shared generic glyph.
    QTemporaryDir refreshDir;
    check(refreshDir.isValid(), "refresh temp dir");
    if (refreshDir.isValid()) {
        const QString rootPath = refreshDir.path();
        auto writeImage = [&](const QString& name, const QColor& color, int side) {
            QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
            image.fill(color);
            check(image.save(QDir(rootPath).filePath(name), "PNG"),
                  "write refresh image");
        };
        auto writeCsd = [&](const QString& type, const QString& extra) {
            const QString xml = QStringLiteral(
                "<GameFile>\n  <PropertyGroup Type=\"%1\" %2/>\n</GameFile>\n")
                .arg(type, extra);
            check(writeFile(QDir(rootPath).filePath(QStringLiteral("b.csd")),
                            xml.toUtf8()), "write refresh csd");
        };
        auto atlasXml = [&](const QString& imagePath) {
            return csiXml(imagePath).toUtf8();
        };
        auto iconHasBadge = [](const QIcon& icon) {
            const QImage image = icon.pixmap(QSize(16, 16), 2.0).toImage();
            if (image.isNull()) return false;
            // The badge occupies the top-left corner at any returned resolution.
            const int x0 = image.width() / 10;
            const int x1 = std::max(x0 + 1, image.width() * 2 / 5);
            const int y0 = image.height() / 10;
            const int y1 = std::max(y0 + 1, image.height() * 2 / 5);
            for (int y = y0; y < y1; ++y) {
                for (int x = x0; x < x1; ++x) {
                    const QColor c = image.pixelColor(x, y);
                    if (c.blue() > 180 && c.red() > 120 && c.green() < 170) return true;
                }
            }
            return false;
        };
        auto iconImage = [](const QIcon& icon) {
            return icon.pixmap(QSize(16, 16), 2.0).toImage();
        };

        writeImage(QStringLiteral("a.png"), QColor(255, 0, 0), 8);
        writeImage(QStringLiteral("c.png"), QColor(0, 0, 255), 8);
        writeImage(QStringLiteral("d.png"), QColor(255, 255, 0), 6);
        writeCsd(QStringLiteral("Scene"), QString());
        check(writeFile(QDir(rootPath).filePath(QStringLiteral("atlas.csi")),
                        atlasXml(QStringLiteral("a.png"))),
              "write initial refresh atlas");

        csdstudio::app::ResourcePanel refreshPanel;
        refreshPanel.resize(280, 200);
        refreshPanel.show();
        refreshPanel.setRootPath(rootPath);
        QTreeView* refreshView = refreshPanel.findChild<QTreeView*>();
        check(refreshView != nullptr, "refresh tree view exists");
        if (refreshView) {
            auto rowOf = [&](const QString& name) {
                return rowForName(refreshView->model(), refreshView->rootIndex(), name);
            };
            check(waitFor([&]() {
                QAbstractItemModel* m = refreshView->model();
                return m && rowForName(m, refreshView->rootIndex(),
                                       QStringLiteral("a.png")) >= 0 &&
                       rowForName(m, refreshView->rootIndex(),
                                  QStringLiteral("d.png")) >= 0 &&
                       rowForName(m, refreshView->rootIndex(),
                                  QStringLiteral("atlas.csi")) >= 0;
            }), "initial refresh fixture is listed");

            auto iconFor = [&](const QString& name) {
                const int row = rowOf(name);
                if (row < 0) return QIcon();
                return refreshView->model()
                    ->data(refreshView->model()->index(row, 0, refreshView->rootIndex()),
                           Qt::DecorationRole)
                    .value<QIcon>();
            };
            auto tooltipFor = [&](const QString& name) {
                const int row = rowOf(name);
                if (row < 0) return QString();
                return refreshView->model()
                    ->data(refreshView->model()->index(row, 0, refreshView->rootIndex()),
                           Qt::ToolTipRole)
                    .toString();
            };

            check(iconHasBadge(iconFor(QStringLiteral("a.png"))),
                  "initial atlas marker points at a.png");
            check(tooltipFor(QStringLiteral("b.csd")).contains(QStringLiteral("场景")),
                  "initial csd type is Scene");

            // Mutate every kind of dependency behind the model's back, then refresh
            // synchronously before the watcher can deliver its own update.
            check(QFile::remove(QDir(rootPath).filePath(QStringLiteral("a.png"))),
                  "remove a.png before refresh");
            writeImage(QStringLiteral("a.png"), QColor(0, 255, 0), 12);
            check(QFile::remove(QDir(rootPath).filePath(QStringLiteral("b.csd"))),
                  "remove b.csd before refresh");
            writeCsd(QStringLiteral("Layer"), QStringLiteral("Version=\"3.10.0.0\""));
            check(QFile::remove(QDir(rootPath).filePath(QStringLiteral("atlas.csi"))),
                  "remove atlas.csi before refresh");
            check(writeFile(QDir(rootPath).filePath(QStringLiteral("atlas.csi")),
                            atlasXml(QStringLiteral("c.png"))),
                  "rewrite atlas to c.png");
            refreshPanel.refresh();

            check(waitFor([&]() {
                QAbstractItemModel* m = refreshView->model();
                return m && rowForName(m, refreshView->rootIndex(),
                                       QStringLiteral("a.png")) >= 0 &&
                       rowForName(m, refreshView->rootIndex(),
                                  QStringLiteral("c.png")) >= 0;
            }), "refresh keeps the tree populated");
            check(tooltipFor(QStringLiteral("b.csd")).contains(QStringLiteral("图层")),
                  "refresh re-reads the csd type");
            check(!iconHasBadge(iconFor(QStringLiteral("a.png"))),
                  "refresh drops the stale a.png atlas marker");
            check(iconHasBadge(iconFor(QStringLiteral("c.png"))),
                  "refresh moves the atlas marker to c.png");
            const QImage aIcon = iconImage(iconFor(QStringLiteral("a.png")));
            const QImage dIcon = iconImage(iconFor(QStringLiteral("d.png")));
            check(!aIcon.isNull() && aIcon == dIcon,
                  "all image rows use one generic picture icon");
        }
    }

    if (failures == 0) std::printf("test_resource_panel ok\n");
    return failures == 0 ? 0 : 1;
}
