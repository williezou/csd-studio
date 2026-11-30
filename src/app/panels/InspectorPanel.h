#pragma once

#include <QScrollArea>
#include <QVBoxLayout>
#include <QWidget>
#include <string>

#include "app/EditorDocument.h"
#include "core/workspace/WorkspacePaths.h"

namespace csdstudio::app {

class InspectorPanel : public QWidget {
    Q_OBJECT

public:
    explicit InspectorPanel(const csdstudio::core::WorkspacePaths& paths, QWidget* parent = nullptr);

    void setWorkspacePaths(const csdstudio::core::WorkspacePaths& paths) { paths_ = paths; }
    void setDocument(EditorDocument* doc);

    // Rebuilds or updates the inspector form for the currently selected SceneNode.
    void refreshInspector(bool forceRebuild = false);

    // Defers a full rebuild to the next event-loop turn. Required when a rebuild is requested
    // from inside a widget signal (e.g. QCheckBox::toggled) because QScrollArea::setWidget()
    // deletes the old form synchronously — destroying the signal emitter mid-emission.
    void scheduleInspectorRebuild();

signals:
    void propertyEdited();
    void openSubCsdRequested(const QString& absCsdPath);

private:
    void rebuildForm(const csdstudio::core::SceneNode& node);

    csdstudio::core::WorkspacePaths paths_;
    EditorDocument* doc_ = nullptr;
    QScrollArea* scrollArea_ = nullptr;
    QWidget* formContainer_ = nullptr;
    bool hasBuiltPath_ = false;
    std::vector<int> builtScenePath_;
    std::string builtCtype_;
    // Unit mode for the Transform section's Position/Size rows: 0 = px, 1 = %.
    int posUnitMode_ = 0;
    int sizeUnitMode_ = 0;
};

} // namespace csdstudio::app
