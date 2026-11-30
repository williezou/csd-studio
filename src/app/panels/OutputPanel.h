#pragma once

#include <QListWidget>
#include <QString>
#include <QWidget>
#include <vector>

#include "csd2csb/CsdLinter.h"

namespace csdstudio::app {

class OutputPanel : public QWidget {
    Q_OBJECT

public:
    explicit OutputPanel(QWidget* parent = nullptr);

    void setLintIssues(const QString& docName, const std::vector<csd2csb::LintIssue>& issues,
                       bool logWhenClean = true);
    void clearLintIssues();
    void appendLog(const QString& message, bool isError = false);
    void clearLogs();

signals:
    void jumpToNodeByName(const QString& nodeName);

private:
    QListWidget* list_ = nullptr;
};

} // namespace csdstudio::app
