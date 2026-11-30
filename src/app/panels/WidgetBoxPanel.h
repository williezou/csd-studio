#pragma once

#include <QTreeWidget>
#include <QWidget>

namespace csdstudio::app {

class WidgetBoxPanel : public QWidget {
    Q_OBJECT

public:
    explicit WidgetBoxPanel(QWidget* parent = nullptr);

signals:
    // Emitted when the user double-clicks / presses Enter on a creatable widget entry.
    void widgetRequested(const QString& ctype, const QString& displayName);

private:
    QTreeWidget* tree_ = nullptr;
};

} // namespace csdstudio::app
