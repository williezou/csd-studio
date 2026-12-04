// Widget-level regression test for the 输出与静态检查 panel: the clear button must
// empty both log lines and lint results, and reflect whether there is anything to
// clear.
#include <QApplication>
#include <QListWidget>
#include <QPushButton>
#include <cstdio>
#include <vector>

#include "app/panels/OutputPanel.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);

    int failures = 0;
    auto check = [&](bool condition, const char* message) {
        if (condition) return;
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", message);
    };

    csdstudio::app::OutputPanel panel;
    panel.resize(420, 240);
    panel.show();

    auto* list = panel.findChild<QListWidget*>();
    auto* clearButton =
        panel.findChild<QPushButton*>(QStringLiteral("outputClearButton"));
    check(list != nullptr, "output list exists");
    check(clearButton != nullptr, "clear button exists");
    if (!list || !clearButton) return 1;

    check(list->count() == 0, "log starts empty");
    check(!clearButton->isEnabled(), "clear button starts disabled");

    panel.appendLog(QStringLiteral("构建完成"));
    panel.appendLog(QStringLiteral("导出失败"), /*isError=*/true);
    std::vector<csd2csb::LintIssue> issues;
    issues.emplace_back("NodeA", "Sprite", "R100", "节点尺寸为 0");
    panel.setLintIssues(QStringLiteral("main.csd"), issues, /*logWhenClean=*/false);
    check(list->count() == 3, "logs and lint issues are listed");
    check(clearButton->isEnabled(), "clear button enables when there is output");

    clearButton->click();
    check(list->count() == 0, "clear button empties the log");
    check(!clearButton->isEnabled(), "clear button disables again when empty");

    // A clean lint result still logs one line, so the button must come back.
    panel.setLintIssues(QStringLiteral("main.csd"), {});
    check(list->count() == 1, "clean lint result logs a summary line");
    check(clearButton->isEnabled(), "clear button enables for a lint summary");

    // A fresh lint result replaces the previous issue rows instead of stacking, so
    // the summary line above plus one issue stays stable across repeated runs.
    std::vector<csd2csb::LintIssue> more;
    more.emplace_back("NodeB", "Layer", "R200", "图层缺少子节点");
    panel.setLintIssues(QStringLiteral("main.csd"), more, /*logWhenClean=*/false);
    panel.setLintIssues(QStringLiteral("main.csd"), more, /*logWhenClean=*/false);
    check(list->count() == 2, "lint results replace instead of stacking");

    if (failures == 0) {
        std::fprintf(stderr, "test_output_panel ok\n");
        return 0;
    }
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
}
