// Widget-level regression test for the resource tree: after files change on disk and
// the user hits 刷新, the tree must re-read the directory even if QFileSystemModel's
// watcher missed the change, and expanded folders / selection should survive.

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QTreeView>
#include <cstdio>
#include <functional>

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

    if (failures == 0) std::printf("test_resource_panel ok\n");
    return failures == 0 ? 0 : 1;
}
