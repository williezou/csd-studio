#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QMouseEvent>
#include <QSettings>
#include <QStringList>
#include <QTimer>
#include <cstdio>
#include <filesystem>

#include "app/MainWindow.h"
#include "app/PathUtils.h"
#include "app/ImageViewerDialog.h"
#include "app/ResourceAudit.h"
#include "app/atlas/AtlasPreviewWidget.h"
#include "app/atlas/PlistFramePickerDialog.h"
#include "app/Theme.h"
#include "core/workspace/WorkspacePaths.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    // applicationName is also used for the QSettings file name, so keep it free of spaces;
    // the user-visible name is set separately.
    app.setApplicationName(QStringLiteral("CSDStudio"));
    app.setApplicationDisplayName(QStringLiteral("CSD Studio"));
    app.setOrganizationName(QStringLiteral("CSDStudio"));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/app.png")));
#ifdef CSDSTUDIO_APP_VERSION
    app.setApplicationVersion(QStringLiteral(CSDSTUDIO_APP_VERSION));
#else
    app.setApplicationVersion(QStringLiteral("0.0.0"));
#endif

    csdstudio::app::applyCocosStudioDarkTheme(app);

    const auto appDir = csdstudio::pathFromQString(QCoreApplication::applicationDirPath());
    auto repoRoot = csdstudio::core::WorkspacePaths::detectProjectRoot(appDir);
    if (!std::filesystem::exists(repoRoot / "csd2csb" / "CMakeLists.txt")) {
        repoRoot = csdstudio::core::WorkspacePaths::detectProjectRoot(std::filesystem::current_path());
    }
    csdstudio::core::WorkspacePaths paths(repoRoot);

    // No project detected next to the executable: fall back to the directory the
    // user mounted last time instead of asking again on every launch.
    if (paths.csdRoot().empty()) {
        const QString lastDir =
            QSettings().value(QStringLiteral("workspace/lastCocosStudioDir")).toString();
        if (!lastDir.isEmpty() && QDir(lastDir).exists()) {
            paths.setCsdRoot(csdstudio::pathFromQString(lastDir));
        }
    }

    // Terminal-only workspace audit: prints every missing resource reference and exits.
    for (int i = 1; i < argc; ++i) {
        if (QString::fromLocal8Bit(argv[i]) != QLatin1String("--audit-resources")) continue;
        if (paths.csdRoot().empty()) {
            std::fprintf(stderr,
                         "未找到工程 cocosstudio 目录，请设置 COCOS_STUDIO_ROOT"
                         "（或 COCOS_RES_ROOT）后重试。\n");
            return 2;
        }
        const auto audit = csdstudio::app::auditWorkspaceResources(paths);
        for (const auto& issue : audit.issues) {
            const QString source = QString::fromStdString(
                paths.toRelativeAssetPath(csdstudio::pathFromQString(issue.sourceFile)));
            std::fprintf(stderr, "%s | %s%s | %s\n",
                         source.toLocal8Bit().constData(),
                         csdstudio::app::resourceIssueKindLabel(issue.kind).toLocal8Bit().constData(),
                         issue.nodeName.isEmpty()
                             ? ""
                             : QStringLiteral(" [%1]").arg(issue.nodeName).toLocal8Bit().constData(),
                         issue.message.toLocal8Bit().constData());
        }
        std::printf("扫描 %d 个文档，检查 %d 处引用，发现 %d 个资源问题\n",
                    audit.scannedDocuments, audit.checkedReferences,
                    static_cast<int>(audit.issues.size()));
        return audit.issues.isEmpty() ? 0 : 1;
    }

    csdstudio::app::MainWindow win(paths);
    win.show();

    // Open any .csd / .csi files passed via CLI arguments (and optional --smoke-screenshot <png>)
    QString smokeScreenshotPath;
    QString smokeSelectName;
    QStringList smokeCreates;
    QString smokeCheckboxText;
    QString smokeLayout;
    QString smokeDropCtype;
    QString smokeAtlasPlist;
    QString smokeAtlasFrame;
    QString smokePreviewDevice;
    QString smokeExportCsbDir;
    double smokeDropX = 0.0;
    double smokeDropY = 0.0;
    bool smokeDropCommit = true;
    bool smokeContextMenu = false;
    bool smokeHelpMenu = false;
    bool smokeTimeline = false;
    bool smokeSkewSet = false;
    double smokeSkewX = 0.0;
    double smokeSkewY = 0.0;
    int smokeAtlasClickRow = -1;
    QString smokeImageViewer;  // --smoke-image-viewer <path>: open an image and verify
    double smokeZoomPercent = 0.0; // --smoke-zoom <percent>: fixed canvas zoom for screenshots
    bool openedFromCommandLine = false;
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QLatin1String("--smoke-screenshot") && i + 1 < argc) {
            smokeScreenshotPath = QString::fromLocal8Bit(argv[++i]);
        } else if (arg == QLatin1String("--smoke-select") && i + 1 < argc) {
            smokeSelectName = QString::fromLocal8Bit(argv[++i]);
        } else if (arg == QLatin1String("--smoke-create") && i + 1 < argc) {
            smokeCreates.append(QString::fromLocal8Bit(argv[++i]));
        } else if (arg == QLatin1String("--smoke-click-checkbox") && i + 1 < argc) {
            smokeCheckboxText = QString::fromLocal8Bit(argv[++i]);
        } else if (arg == QLatin1String("--smoke-layout") && i + 1 < argc) {
            smokeLayout = QString::fromLocal8Bit(argv[++i]);
        } else if ((arg == QLatin1String("--smoke-drop") ||
                    arg == QLatin1String("--smoke-drop-preview")) && i + 3 < argc) {
            smokeDropCommit = (arg == QLatin1String("--smoke-drop"));
            smokeDropCtype = QString::fromLocal8Bit(argv[++i]);
            smokeDropX = QString::fromLocal8Bit(argv[++i]).toDouble();
            smokeDropY = QString::fromLocal8Bit(argv[++i]).toDouble();
        } else if (arg == QLatin1String("--smoke-atlas-picker") && i + 1 < argc) {
            smokeAtlasPlist = QString::fromLocal8Bit(argv[++i]);
            if (i + 1 < argc && !QString::fromLocal8Bit(argv[i + 1]).startsWith(QLatin1String("--"))) {
                smokeAtlasFrame = QString::fromLocal8Bit(argv[++i]);
            }
        } else if (arg == QLatin1String("--smoke-set-skew")) {
            bool okX = false;
            bool okY = false;
            if (i + 2 < argc) {
                smokeSkewX = QString::fromLocal8Bit(argv[i + 1]).toDouble(&okX);
                smokeSkewY = QString::fromLocal8Bit(argv[i + 2]).toDouble(&okY);
            }
            if (!okX || !okY) {
                qCritical("--smoke-set-skew requires two numeric degrees, e.g. --smoke-set-skew 7 -3");
                return 2;
            }
            i += 2;
            smokeSkewSet = true;
        } else if (arg == QLatin1String("--smoke-atlas-click-row") && i + 1 < argc) {
            smokeAtlasClickRow = QString::fromLocal8Bit(argv[++i]).toInt();
        } else if (arg == QLatin1String("--smoke-image-viewer") && i + 1 < argc) {
            smokeImageViewer = QString::fromLocal8Bit(argv[++i]);
        } else if (arg == QLatin1String("--smoke-zoom") && i + 1 < argc) {
            smokeZoomPercent = QString::fromLocal8Bit(argv[++i]).toDouble();
        } else if (arg == QLatin1String("--smoke-context-menu")) {
            smokeContextMenu = true;
        } else if (arg == QLatin1String("--smoke-help-menu")) {
            smokeHelpMenu = true;
        } else if (arg == QLatin1String("--smoke-timeline")) {
            smokeTimeline = true;
        } else if (arg == QLatin1String("--smoke-preview") && i + 1 < argc) {
            smokePreviewDevice = QString::fromLocal8Bit(argv[++i]);
        } else if (arg == QLatin1String("--smoke-export-csb") && i + 1 < argc) {
            smokeExportCsbDir = QString::fromLocal8Bit(argv[++i]);
        } else if ((arg.endsWith(QLatin1String(".csd"), Qt::CaseInsensitive) ||
                    arg.endsWith(QLatin1String(".csi"), Qt::CaseInsensitive)) &&
                   QFileInfo::exists(arg)) {
            win.openCsdFile(arg);
            openedFromCommandLine = true;
        }
    }

    if (!smokeSelectName.isEmpty()) {
        win.selectNodeByName(smokeSelectName);
    }
    for (const QString& ctype : smokeCreates) {
        win.createNodeForSmoke(ctype);
    }
    if (!smokeCheckboxText.isEmpty()) {
        win.clickInspectorCheckboxForSmoke(smokeCheckboxText);
    }
    if (smokeSkewSet && !win.setInspectorSkewForSmoke(smokeSkewX, smokeSkewY)) {
        qCritical("--smoke-set-skew failed: no selectable node, or the value exceeds the "
                  "±3600 spin-box range");
        return 2;
    }
    if (!smokeLayout.isEmpty()) {
        win.applyLayoutPresetForSmoke(smokeLayout);
    }
    if (smokeTimeline) {
        win.showTimelineForSmoke();
    }
    if (smokeZoomPercent > 0.0) {
        if (auto* viewport = win.findChild<csdstudio::app::SceneViewport*>()) {
            viewport->setZoomLevel(smokeZoomPercent / 100.0);
        }
    }
    // Automated runs must not overwrite the user's remembered window layout.
    if (!smokeScreenshotPath.isEmpty() || smokeContextMenu || smokeHelpMenu ||
        smokeTimeline || !smokeLayout.isEmpty() || !smokeSelectName.isEmpty() ||
        smokeZoomPercent > 0.0 ||
        !smokeCreates.isEmpty() ||
        !smokeCheckboxText.isEmpty() || smokeSkewSet || !smokeDropCtype.isEmpty() ||
        !smokeAtlasPlist.isEmpty() || smokeAtlasClickRow >= 0 || !smokeImageViewer.isEmpty() ||
        !smokePreviewDevice.isEmpty() || !smokeExportCsbDir.isEmpty()) {
        app.setProperty("csdstudioSmoke", true);
    }

    // Reopen the CSD tabs from the previous session unless this launch already
    // opened files from the command line (or is an automated smoke run).
    if (!openedFromCommandLine) win.restoreSessionDocuments();

    if (!smokePreviewDevice.isEmpty()) {
        QTimer::singleShot(250, &win, [&win, smokePreviewDevice]() {
            auto* combo = win.findChild<QComboBox*>(
                QStringLiteral("comboPreviewResolution"));
            if (!combo) {
                qCritical("--smoke-preview failed: preview combo not found");
                return;
            }
            const int index = combo->findText(smokePreviewDevice, Qt::MatchContains);
            if (index < 0) {
                qCritical("--smoke-preview failed: no preset matching '%s'",
                          smokePreviewDevice.toLocal8Bit().constData());
                return;
            }
            combo->setCurrentIndex(index);
        });
    }

    if (!smokeExportCsbDir.isEmpty()) {
        QTimer::singleShot(300, &win, [&win, smokeExportCsbDir]() {
            win.exportCurrentCsbForSmoke(smokeExportCsbDir);
        });
    }

    // Simulate a widget drag-drop from the 控件 panel at a viewport-local point.
    if (!smokeDropCtype.isEmpty()) {
        QTimer::singleShot(120, &win, [&win, smokeDropCtype, smokeDropX, smokeDropY, smokeDropCommit]() {
            win.simulateWidgetDropForSmoke(smokeDropCtype, smokeDropX, smokeDropY, smokeDropCommit);
        });
    }

    // Pop the node context menu shortly after the event loop starts (the popup is a
    // separate top-level window, so capture the screen rather than win.grab()).
    if (smokeContextMenu) {
        QTimer::singleShot(300, &win, [&win]() { win.openHierarchyContextMenuForSmoke(); });
    }
    if (smokeHelpMenu) {
        QTimer::singleShot(300, &win, [&win]() { win.openHelpMenuForSmoke(); });
    }
    if (!smokeAtlasPlist.isEmpty()) {
        QTimer::singleShot(250, &win, [&win, &paths, smokeAtlasPlist, smokeAtlasFrame]() {
            auto* picker = new csdstudio::app::PlistFramePickerDialog(
                paths, smokeAtlasPlist, smokeAtlasFrame, &win);
            picker->setAttribute(Qt::WA_DeleteOnClose);
            picker->show();
        });
    }

    if (smokeAtlasClickRow >= 0) {
        QTimer::singleShot(300, &win, [&win, smokeAtlasClickRow]() {
            csdstudio::app::AtlasPreviewWidget* preview = nullptr;
            for (QWidget* widget : win.findChildren<QWidget*>()) {
                if (auto* candidate = dynamic_cast<csdstudio::app::AtlasPreviewWidget*>(widget)) {
                    preview = candidate;
                    break;
                }
            }
            if (!preview) {
                qCritical("--smoke-atlas-click-row failed: no atlas preview widget");
                return;
            }
            const QPointF local = preview->placementCenterForSmoke(smokeAtlasClickRow);
            if (local.isNull()) {
                qCritical("--smoke-atlas-click-row failed: row %d is not packed",
                          smokeAtlasClickRow);
                return;
            }
            const QPointF global = preview->mapToGlobal(local);
            QMouseEvent press(QEvent::MouseButtonPress, local, global, Qt::LeftButton,
                              Qt::LeftButton, Qt::NoModifier);
            QMouseEvent release(QEvent::MouseButtonRelease, local, global, Qt::LeftButton,
                                Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(preview, &press);
            QApplication::sendEvent(preview, &release);
        });
    }

    if (!smokeImageViewer.isEmpty()) {
        QTimer::singleShot(300, &win, [&win, &app, smokeImageViewer]() {
            csdstudio::app::showImagePreview(smokeImageViewer, &win);
            QTimer::singleShot(400, &app, [&app]() {
                int viewers = 0;
                csdstudio::app::ImageViewerDialog* viewer = nullptr;
                for (QWidget* widget : QApplication::topLevelWidgets()) {
                    if (auto* v = qobject_cast<csdstudio::app::ImageViewerDialog*>(widget)) {
                        ++viewers;
                        viewer = v;
                    }
                }
                if (viewers != 1 || !viewer || !viewer->isVisible()) {
                    qCritical("--smoke-image-viewer failed: expected exactly one visible "
                              "image viewer, found %d", viewers);
                    app.exit(1);
                } else if (!viewer->hasImage()) {
                    qCritical("--smoke-image-viewer failed: image did not load");
                    app.exit(1);
                } else {
                    // Exercise zoom-in, zoom-out, and reset to confirm the canvas works.
                    viewer->stepZoom(1.5);
                    const double zoomed = viewer->zoomScale();
                    viewer->stepZoom(1.0 / 1.5);
                    viewer->resetView();
                    if (zoomed <= 0.0 ||
                        viewer->zoomScale() <= 0.0) {
                        qCritical("--smoke-image-viewer failed: zoom did not move");
                        app.exit(1);
                    } else {
                        qDebug("--smoke-image-viewer ok");
                        app.quit();
                    }
                }
            });
        });
    }

    if (!smokeScreenshotPath.isEmpty()) {
        QTimer::singleShot(400, &win, [&win, &app, smokeScreenshotPath]() {
            QWidget* target = &win;
            for (QWidget* candidate : QApplication::topLevelWidgets()) {
                if (candidate != &win && candidate->isVisible()) target = candidate;
            }
            target->grab().save(smokeScreenshotPath);
            app.quit();
        });
    }

    return app.exec();
}
