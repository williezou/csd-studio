#pragma once

#include <QColor>
#include <QHash>
#include <QImage>
#include <QString>
#include <QStringList>
#include <QTransform>
#include <QVector>
#include <array>
#include <memory>

class QPainter;

namespace csdstudio::renderer {

// ---------------------------------------------------------------------------
// Spine 3.x JSON preview runtime (editor-side subset)
//
// Parses the text format exported by Spine 3.x (skeleton JSON, .atlas and page
// images) and renders a pose with QPainter. Supported: bones, slots, skins,
// region attachments, weighted/unweighted meshes, linked meshes, slot colors,
// draw order and linear/stepped/cubic-bezier keyframes. Constraints (IK,
// transform, path) and deform timelines are intentionally ignored: the canvas
// previews the authored motion, the game runtime remains authoritative.
// ---------------------------------------------------------------------------

struct SpineCurve {
    bool stepped = false;
    bool hasCurve = false;
    // Cubic bezier control points (x1, y1, x2, y2); the curve starts at (0,0)
    // and ends at (1,1) like the Spine timeline editor.
    std::array<double, 4> points{{0.0, 0.0, 1.0, 1.0}};
};

struct SpineRotateKey {
    double time = 0.0;
    double angle = 0.0;
    SpineCurve curve;
};

struct SpineVecKey {
    double time = 0.0;
    double x = 0.0;
    double y = 0.0;
    SpineCurve curve;
};

struct SpineAttachmentKey {
    double time = 0.0;
    QString name;
};

struct SpineColorKey {
    double time = 0.0;
    QColor color;
    SpineCurve curve;
};

struct SpineDrawOrderOffset {
    int slot = -1;
    int offset = 0;
};

struct SpineDrawOrderKey {
    double time = 0.0;
    QVector<SpineDrawOrderOffset> offsets;
};

struct SpineBone {
    QString name;
    int parent = -1;
    QString transformMode = QStringLiteral("normal"); // normal / onlyTranslation / noScale / noRotationOrReflection
    double x = 0.0;
    double y = 0.0;
    double rotation = 0.0;
    double scaleX = 1.0;
    double scaleY = 1.0;
    double shearX = 0.0;
    double shearY = 0.0;
};

struct SpineSlot {
    QString name;
    QString boneName;
    int bone = -1;
    QString attachment;
    QColor color{255, 255, 255, 255};
    QString blend = QStringLiteral("normal");
};

struct SpineMeshInfluence {
    int bone = -1; // -1 marks an unweighted vertex (x/y are in slot bone space)
    double x = 0.0;
    double y = 0.0;
    double weight = 1.0;
};

struct SpineMeshVertex {
    QVector<SpineMeshInfluence> influences;
};

struct SpineAttachment {
    enum class Kind { Region, Mesh, Skipped };

    Kind kind = Kind::Region;
    QString name;
    QString path;    // atlas region name
    double x = 0.0;
    double y = 0.0;
    double rotation = 0.0;
    double scaleX = 1.0;
    double scaleY = 1.0;
    double width = 0.0;
    double height = 0.0;

    QVector<SpineMeshVertex> meshVertices;
    QVector<double> uvs; // normalized to the (trimmed) atlas region
    QVector<int> triangles;

    // linkedmesh-only references, resolved during loading.
    QString linkedParent;
    QString linkedSkin;
};

// One upright, trimmed crop of an atlas page (rotation and trim already
// resolved), so drawing can address it as a plain image.
struct SpineAtlasRegion {
    QString name;
    int width = 0;  // upright trimmed size in pixels
    int height = 0;
    int originalWidth = 0;
    int originalHeight = 0;
    int offsetX = 0;
    int offsetY = 0;
    bool rotated = false;
    QImage image;
    mutable QHash<QRgb, QImage> tintCache;
};

struct SpineBoneTimeline {
    QVector<SpineRotateKey> rotate;
    QVector<SpineVecKey> translate;
    QVector<SpineVecKey> scale;
    QVector<SpineVecKey> shear;
};

struct SpineSlotTimeline {
    QVector<SpineAttachmentKey> attachment;
    QVector<SpineColorKey> color;
};

// One keyed event inside an animation (`animations[].events[]`). Editor-only:
// the canvas preview shows them in the inspector; nothing is exported.
struct SpineEvent {
    double time = 0.0;
    QString name;
    int intValue = 0;
    double floatValue = 0.0;
    QString stringValue;
    double volume = 1.0;
};

struct SpineAnimation {
    QString name;
    double duration = 0.0;
    QHash<QString, SpineBoneTimeline> bones;
    QHash<QString, SpineSlotTimeline> slotTimelines;
    QVector<SpineDrawOrderKey> drawOrder;
    bool hasDrawOrder = false;
    QVector<SpineEvent> events; // sorted by time
};

struct SpineSkeleton {
    QString version;
    double width = 0.0;
    double height = 0.0;

    QVector<SpineBone> bones;
    QHash<QString, int> boneIndex;
    QVector<SpineSlot> slotList;
    QHash<QString, int> slotIndex;

    // skin -> slot -> attachment
    QHash<QString, QHash<QString, QHash<QString, SpineAttachment>>> skins;
    QStringList skinNames;

    QHash<QString, SpineAnimation> animations;
    QStringList animationNames;

    QHash<QString, SpineAtlasRegion> regions;

    QString jsonPath;
    QString atlasPath;
    QString error;
    bool loaded = false;

    const SpineAnimation* animation(const QString& name) const;
    const SpineAtlasRegion* region(const QString& name) const;
    // Looks the attachment up in `skinName`, then in "default".
    const SpineAttachment* attachment(const QString& skinName,
                                      const QString& slotName,
                                      const QString& attachmentName) const;
    QString firstAnimation() const;
};

struct SpineRenderOptions {
    QString animation; // empty -> first animation
    QString skin;      // empty -> "default" (or the first skin)
    bool loop = true;
    double elapsedSeconds = 0.0;
    QColor tint{255, 255, 255, 255};
    double opacity = 1.0;
};

struct SpineRenderResult {
    double duration = 0.0;
    bool animating = false;
    int drawnSlots = 0;
};

// Loads `<name>.json` and the sibling `<name>.atlas` (plus page images).
// Returns null and fills `errorOut` when the JSON is not a Spine 3.x skeleton
// or the atlas/pages cannot be read.
std::unique_ptr<SpineSkeleton> loadSpineSkeleton(const QString& jsonPath,
                                                 QString* errorOut = nullptr);

// Renders one pose into the painter's current coordinate system, which is
// expected to be skeleton space (Y-up, origin at the skeleton root).
SpineRenderResult renderSpine(QPainter& painter,
                              const SpineSkeleton& skeleton,
                              const SpineRenderOptions& options);

} // namespace csdstudio::renderer
