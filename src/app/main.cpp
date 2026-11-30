#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QStringList>
#include <QTimer>
#include <filesystem>

#include "app/MainWindow.h"
#include "app/Theme.h"
#include "core/workspace/WorkspacePaths.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    // applicationName is also used for the QSettings file name, so keep it free of spaces;
    // the user-visible name is set separately.
    app.setApplicationName(QStringLiteral("CSDStudio"));
    app.setApplicationDisplayName(QStringLiteral("CSD Studio"));
    app.setOrganizationName(QStringLiteral("CSDStudio"));
#ifdef CSDSTUDIO_APP_VERSION
    app.setApplicationVersion(QStringLiteral(CSDSTUDIO_APP_VERSION));
#else
    app.setApplicationVersion(QStringLiteral("0.0.0"));
#endif

    csdstudio::app::applyCocosStudioDarkTheme(app);

    const auto appDir = std::filesystem::path(QCoreApplication::applicationDirPath().toStdString());
    auto repoRoot = csdstudio::core::WorkspacePaths::detectProjectRoot(appDir);
    if (!std::filesystem::exists(repoRoot / "csd2csb" / "CMakeLists.txt")) {
        repoRoot = csdstudio::core::WorkspacePaths::detectProjectRoot(std::filesystem::current_path());
    }
    csdstudio::core::WorkspacePaths paths(repoRoot);

    csdstudio::app::MainWindow win(paths);
    win.show();

    // Open any .csd / .csi files passed via CLI arguments (and optional --smoke-screenshot <png>)
    QString smokeScreenshotPath;
    QString smokeSelectName;
    QStringList smokeCreates;
    QString smokeCheckboxText;
    QString smokeLayout;
    QString smokeDropCtype;
    double smokeDropX = 0.0;
    double smokeDropY = 0.0;
    bool smokeDropCommit = true;
    bool smokeContextMenu = false;
    bool smokeHelpMenu = false;
    bool smokeSkewSet = false;
    double smokeSkewX = 0.0;
    double smokeSkewY = 0.0;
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
        } else if (arg == QLatin1String("--smoke-context-menu")) {
            smokeContextMenu = true;
        } else if (arg == QLatin1String("--smoke-help-menu")) {
            smokeHelpMenu = true;
        } else if ((arg.endsWith(QLatin1String(".csd"), Qt::CaseInsensitive) ||
                    arg.endsWith(QLatin1String(".csi"), Qt::CaseInsensitive)) &&
                   QFileInfo::exists(arg)) {
            win.openCsdFile(arg);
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
    // Automated runs must not overwrite the user's remembered window layout.
    if (!smokeScreenshotPath.isEmpty() || smokeContextMenu || smokeHelpMenu ||
        !smokeLayout.isEmpty() || !smokeSelectName.isEmpty() || !smokeCreates.isEmpty() ||
        !smokeCheckboxText.isEmpty() || smokeSkewSet || !smokeDropCtype.isEmpty()) {
        app.setProperty("csdstudioSmoke", true);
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
