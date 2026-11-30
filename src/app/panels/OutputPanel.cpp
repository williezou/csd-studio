#include "app/panels/OutputPanel.h"

#include <QDateTime>
#include <QVBoxLayout>

namespace csdstudio::app {

namespace {
constexpr int kRoleIsLint = Qt::UserRole;
constexpr int kRoleIssueNodeName = Qt::UserRole + 1;
}

OutputPanel::OutputPanel(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);

    list_ = new QListWidget(this);
    list_->setAlternatingRowColors(false);
    layout->addWidget(list_, 1);

    connect(list_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        const QString nodeName = item->data(kRoleIssueNodeName).toString();
        if (!nodeName.isEmpty() && nodeName != QLatin1String("<Animation>")) {
            emit jumpToNodeByName(nodeName);
        }
    });
}

void OutputPanel::clearLintIssues() {
    // Remove previous [检查] items while preserving recent build/export logs
    for (int i = list_->count() - 1; i >= 0; --i) {
        if (list_->item(i)->data(kRoleIsLint).toBool()) {
            delete list_->takeItem(i);
        }
    }
}

void OutputPanel::setLintIssues(const QString& docName,
                                const std::vector<csd2csb::LintIssue>& issues,
                                bool logWhenClean) {
    clearLintIssues();

    if (issues.empty()) {
        if (logWhenClean) {
            appendLog(QStringLiteral("[静态检查] %1：0 项警告，符合 Cocos Studio 3.10 与原生 CSB 规范")
                          .arg(docName));
        }
        return;
    }

    for (const auto& issue : issues) {
        const bool hasFile = !issue.file.empty();
        const QString location = hasFile ? QString::fromStdString(issue.file) : docName;
        const QString suffix = hasFile ? QString() : QStringLiteral("  (点击定位)");
        const QString text = QStringLiteral("⚠ [%1] %2 · 节点 %3 (%4)：%5%6")
                                 .arg(QString::fromStdString(issue.rule),
                                      location,
                                      QString::fromStdString(issue.nodeName),
                                      QString::fromStdString(issue.ctype),
                                      QString::fromStdString(issue.message),
                                      suffix);
        auto* item = new QListWidgetItem(text, list_);
        item->setForeground(QColor(235, 180, 65));
        item->setData(kRoleIsLint, true);
        if (!hasFile) {
            item->setData(kRoleIssueNodeName, QString::fromStdString(issue.nodeName));
        }
    }
    list_->scrollToBottom();
}

void OutputPanel::appendLog(const QString& message, bool isError) {
    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    auto* item = new QListWidgetItem(QStringLiteral("[%1] %2").arg(ts, message), list_);
    item->setForeground(isError ? QColor(235, 95, 90) : QColor(165, 175, 190));
    list_->scrollToBottom();
}

void OutputPanel::clearLogs() {
    list_->clear();
}

} // namespace csdstudio::app
