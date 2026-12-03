#include "renderer/SpineSystem.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <algorithm>
#include <functional>
#include <cmath>
#include <numeric>

namespace csdstudio::renderer {

namespace {

constexpr double kPi = 3.14159265358979323846;

double degToRad(double deg) { return deg * kPi / 180.0; }

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }

QString jsonString(const QJsonObject& obj, const char* key, const QString& fallback = {}) {
    const QJsonValue v = obj.value(QLatin1String(key));
    return v.isString() ? v.toString() : fallback;
}

double jsonNumber(const QJsonObject& obj, const char* key, double fallback) {
    const QJsonValue v = obj.value(QLatin1String(key));
    return v.isDouble() ? v.toDouble() : fallback;
}

// Spine colors are "RRGGBB" or "RRGGBBAA" strings.
QColor parseColor(const QString& text, const QColor& fallback) {
    const QString s = text.trimmed();
    if (s.size() != 6 && s.size() != 8) return fallback;
    bool ok = false;
    const uint value = s.toUInt(&ok, 16);
    if (!ok) return fallback;
    if (s.size() == 6) {
        return QColor(static_cast<int>((value >> 16) & 0xff),
                      static_cast<int>((value >> 8) & 0xff),
                      static_cast<int>(value & 0xff), 255);
    }
    return QColor(static_cast<int>((value >> 24) & 0xff),
                  static_cast<int>((value >> 16) & 0xff),
                  static_cast<int>((value >> 8) & 0xff),
                  static_cast<int>(value & 0xff));
}

SpineCurve parseCurve(const QJsonObject& key) {
    SpineCurve curve;
    const QJsonValue value = key.value(QStringLiteral("curve"));
    if (value.isString()) {
        curve.stepped = value.toString() == QLatin1String("stepped");
    } else if (value.isArray()) {
        const QJsonArray points = value.toArray();
        if (points.size() >= 4) {
            curve.hasCurve = true;
            for (int i = 0; i < 4; ++i) curve.points[static_cast<size_t>(i)] = points.at(i).toDouble();
        }
    }
    return curve;
}

QVector<SpineRotateKey> parseRotateKeys(const QJsonArray& array) {
    QVector<SpineRotateKey> keys;
    keys.reserve(array.size());
    for (const QJsonValue& v : array) {
        const QJsonObject key = v.toObject();
        SpineRotateKey k;
        k.time = jsonNumber(key, "time", 0.0);
        k.angle = jsonNumber(key, "angle", 0.0);
        k.curve = parseCurve(key);
        keys.push_back(k);
    }
    std::sort(keys.begin(), keys.end(),
              [](const SpineRotateKey& a, const SpineRotateKey& b) { return a.time < b.time; });
    return keys;
}

QVector<SpineVecKey> parseVecKeys(const QJsonArray& array, const char* xKey, const char* yKey,
                                 double defaultValue = 0.0) {
    QVector<SpineVecKey> keys;
    keys.reserve(array.size());
    for (const QJsonValue& v : array) {
        const QJsonObject key = v.toObject();
        SpineVecKey k;
        k.time = jsonNumber(key, "time", 0.0);
        k.x = jsonNumber(key, xKey, defaultValue);
        k.y = jsonNumber(key, yKey, defaultValue);
        k.curve = parseCurve(key);
        keys.push_back(k);
    }
    std::sort(keys.begin(), keys.end(),
              [](const SpineVecKey& a, const SpineVecKey& b) { return a.time < b.time; });
    return keys;
}

QVector<SpineAttachmentKey> parseAttachmentKeys(const QJsonArray& array) {
    QVector<SpineAttachmentKey> keys;
    keys.reserve(array.size());
    for (const QJsonValue& v : array) {
        const QJsonObject key = v.toObject();
        SpineAttachmentKey k;
        k.time = jsonNumber(key, "time", 0.0);
        k.name = jsonString(key, "name");
        keys.push_back(k);
    }
    std::sort(keys.begin(), keys.end(),
              [](const SpineAttachmentKey& a, const SpineAttachmentKey& b) { return a.time < b.time; });
    return keys;
}

QVector<SpineColorKey> parseColorKeys(const QJsonArray& array) {
    QVector<SpineColorKey> keys;
    keys.reserve(array.size());
    for (const QJsonValue& v : array) {
        const QJsonObject key = v.toObject();
        SpineColorKey k;
        k.time = jsonNumber(key, "time", 0.0);
        k.color = parseColor(jsonString(key, "color"), QColor(255, 255, 255, 255));
        k.curve = parseCurve(key);
        keys.push_back(k);
    }
    std::sort(keys.begin(), keys.end(),
              [](const SpineColorKey& a, const SpineColorKey& b) { return a.time < b.time; });
    return keys;
}

template <typename Key>
int lastKeyIndex(const QVector<Key>& keys, double time) {
    int lo = 0;
    int hi = keys.size() - 1;
    int result = -1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (keys[mid].time <= time) {
            result = mid;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return result;
}

// Solves x(u) = progress on the normalized cubic bezier and returns y(u).
double bezierProgress(double progress, const std::array<double, 4>& points) {
    const double x = clamp01(progress);
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    auto curveAxis = [](double u, double p1, double p2) {
        const double v = 1.0 - u;
        return 3.0 * v * v * u * p1 + 3.0 * v * u * u * p2 + u * u * u;
    };
    double lo = 0.0;
    double hi = 1.0;
    for (int i = 0; i < 24; ++i) {
        const double mid = (lo + hi) * 0.5;
        if (curveAxis(mid, points[0], points[2]) < x) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return curveAxis((lo + hi) * 0.5, points[1], points[3]);
}

template <typename Key>
double segmentRatio(const Key& from, const Key& to, double time) {
    const double span = to.time - from.time;
    if (span <= 1e-9) return 1.0;
    const double ratio = clamp01((time - from.time) / span);
    if (from.curve.stepped) return 0.0;
    if (from.curve.hasCurve) return bezierProgress(ratio, from.curve.points);
    return ratio;
}

bool sampleRotate(const QVector<SpineRotateKey>& keys, double time, double* out) {
    const int i = lastKeyIndex(keys, time);
    if (i < 0) return false;
    *out = keys[i].angle;
    if (i + 1 < keys.size()) {
        const double r = segmentRatio(keys[i], keys[i + 1], time);
        // Spine interpolates the shortest angular difference across +/-180 degrees.
        double delta = keys[i + 1].angle - keys[i].angle;
        delta -= 360.0 * std::ceil((delta - 180.0) / 360.0);
        *out += delta * r;
    }
    return true;
}

bool sampleVec(const QVector<SpineVecKey>& keys, double time, double* outX, double* outY) {
    const int i = lastKeyIndex(keys, time);
    if (i < 0) return false;
    *outX = keys[i].x;
    *outY = keys[i].y;
    if (i + 1 < keys.size()) {
        const double r = segmentRatio(keys[i], keys[i + 1], time);
        *outX += (keys[i + 1].x - keys[i].x) * r;
        *outY += (keys[i + 1].y - keys[i].y) * r;
    }
    return true;
}

bool sampleColor(const QVector<SpineColorKey>& keys, double time, QColor* out) {
    const int i = lastKeyIndex(keys, time);
    if (i < 0) return false;
    *out = keys[i].color;
    if (i + 1 < keys.size()) {
        const double r = segmentRatio(keys[i], keys[i + 1], time);
        const QColor& a = keys[i].color;
        const QColor& b = keys[i + 1].color;
        const auto mix = [r](int av, int bv) {
            return static_cast<int>(std::lround(av + (bv - av) * r));
        };
        out->setRgb(mix(a.red(), b.red()), mix(a.green(), b.green()),
                    mix(a.blue(), b.blue()), mix(a.alpha(), b.alpha()));
    }
    return true;
}

bool sampleAttachment(const QVector<SpineAttachmentKey>& keys, double time, QString* out) {
    const int i = lastKeyIndex(keys, time);
    if (i < 0) return false;
    *out = keys[i].name;
    return true;
}

const SpineDrawOrderKey* sampleDrawOrder(const QVector<SpineDrawOrderKey>& keys, double time) {
    const int i = lastKeyIndex(keys, time);
    return i < 0 ? nullptr : &keys[i];
}

QTransform spineMatrix(double a, double b, double c, double d, double x, double y) {
    // Spine matrix [a b; c d] applied to (x, y); Qt's m21 is Spine's b.
    return QTransform(a, c, b, d, x, y);
}

SpineAttachment parseAttachment(const QString& name, const QJsonObject& obj) {
    SpineAttachment att;
    att.name = name;
    att.path = jsonString(obj, "path", name);

    const QString type = jsonString(obj, "type", QStringLiteral("region"));
    if (type == QLatin1String("region")) {
        att.kind = SpineAttachment::Kind::Region;
        att.x = jsonNumber(obj, "x", 0.0);
        att.y = jsonNumber(obj, "y", 0.0);
        att.rotation = jsonNumber(obj, "rotation", 0.0);
        att.scaleX = jsonNumber(obj, "scaleX", 1.0);
        att.scaleY = jsonNumber(obj, "scaleY", 1.0);
        att.width = jsonNumber(obj, "width", 0.0);
        att.height = jsonNumber(obj, "height", 0.0);
        return att;
    }

    if (type == QLatin1String("mesh") || type == QLatin1String("linkedmesh")) {
        if (type == QLatin1String("linkedmesh")) {
            att.kind = SpineAttachment::Kind::Skipped; // resolved after every skin is parsed
            att.linkedParent = jsonString(obj, "parent");
            att.linkedSkin = jsonString(obj, "skin");
            att.width = jsonNumber(obj, "width", 0.0);
            att.height = jsonNumber(obj, "height", 0.0);
            return att;
        }

        att.kind = SpineAttachment::Kind::Mesh;
        att.width = jsonNumber(obj, "width", 0.0);
        att.height = jsonNumber(obj, "height", 0.0);

        const QJsonArray verts = obj.value(QStringLiteral("vertices")).toArray();
        const QJsonArray uvArray = obj.value(QStringLiteral("uvs")).toArray();
        const QJsonArray triArray = obj.value(QStringLiteral("triangles")).toArray();
        for (const QJsonValue& v : uvArray) att.uvs.push_back(v.toDouble());
        for (const QJsonValue& v : triArray) att.triangles.push_back(v.toInt());

        if (verts.size() == uvArray.size()) {
            // Unweighted: pairs in slot bone space.
            for (int i = 0; i + 1 < verts.size(); i += 2) {
                SpineMeshVertex vertex;
                SpineMeshInfluence influence;
                influence.bone = -1;
                influence.x = verts.at(i).toDouble();
                influence.y = verts.at(i + 1).toDouble();
                vertex.influences.push_back(influence);
                att.meshVertices.push_back(vertex);
            }
        } else {
            // Weighted: [count, (boneIndex, x, y, weight) * count] per vertex.
            int i = 0;
            while (i < verts.size()) {
                const int count = verts.at(i).toInt();
                ++i;
                SpineMeshVertex vertex;
                for (int k = 0; k < count && i + 3 < verts.size(); ++k) {
                    SpineMeshInfluence influence;
                    influence.bone = verts.at(i).toInt();
                    influence.x = verts.at(i + 1).toDouble();
                    influence.y = verts.at(i + 2).toDouble();
                    influence.weight = verts.at(i + 3).toDouble();
                    i += 4;
                    vertex.influences.push_back(influence);
                }
                att.meshVertices.push_back(vertex);
            }
        }
        return att;
    }

    att.kind = SpineAttachment::Kind::Skipped;
    return att;
}

SpineAttachment* findAttachment(SpineSkeleton& skeleton,
                                const QString& skinName,
                                const QString& slotName,
                                const QString& attachmentName) {
    auto skinIt = skeleton.skins.find(skinName);
    if (skinIt == skeleton.skins.end()) return nullptr;
    auto slotIt = skinIt.value().find(slotName);
    if (slotIt == skinIt.value().end()) return nullptr;
    auto attIt = slotIt.value().find(attachmentName);
    if (attIt == slotIt.value().end()) return nullptr;
    return &attIt.value();
}

void resolveLinkedMesh(SpineSkeleton& skeleton,
                       const QString& skinName,
                       const QString& slotName,
                       const QString& attachmentName,
                       int depth) {
    if (depth > 8) return;
    SpineAttachment* att = findAttachment(skeleton, skinName, slotName, attachmentName);
    if (!att || att->linkedParent.isEmpty()) return;

    const QString parentSkin = att->linkedSkin.isEmpty() ? skinName : att->linkedSkin;
    resolveLinkedMesh(skeleton, parentSkin, slotName, att->linkedParent, depth + 1);
    SpineAttachment* parent = findAttachment(skeleton, parentSkin, slotName, att->linkedParent);
    if (!parent && parentSkin != QLatin1String("default")) {
        resolveLinkedMesh(skeleton, QStringLiteral("default"), slotName, att->linkedParent, depth + 1);
        parent = findAttachment(skeleton, QStringLiteral("default"), slotName, att->linkedParent);
    }
    if (!parent || parent->kind != SpineAttachment::Kind::Mesh) {
        att->kind = SpineAttachment::Kind::Skipped;
        return;
    }

    const QString ownPath = att->path;
    const double ownWidth = att->width;
    const double ownHeight = att->height;
    att->kind = SpineAttachment::Kind::Mesh;
    att->meshVertices = parent->meshVertices;
    att->uvs = parent->uvs;
    att->triangles = parent->triangles;
    if (!ownPath.isEmpty()) att->path = ownPath;
    if (ownWidth > 0.0) att->width = ownWidth;
    if (ownHeight > 0.0) att->height = ownHeight;
}

bool parseAtlas(const QString& atlasPath, SpineSkeleton* skeleton, QString* errorOut) {
    QFile file(atlasPath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = QStringLiteral("无法打开图集文件：%1").arg(atlasPath);
        return false;
    }
    const QString text = QString::fromUtf8(file.readAll());
    QStringList lines = text.split(QLatin1Char('\n'));
    for (QString& line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
    }

    const QDir atlasDir = QFileInfo(atlasPath).absoluteDir();

    // Atlas files in the wild mix two indentation styles (LibGDX indents page
    // and region attributes, Spine/TexturePacker may not). Group by block name
    // instead: every line without ':' starts a block (page image or region),
    // every "key: value" line belongs to the current block.
    struct Block {
        QString name;
        QHash<QString, QString> attrs;
    };
    QVector<Block> blocks;
    for (const QString& raw : lines) {
        const QString trimmed = raw.trimmed();
        if (trimmed.isEmpty()) continue;
        const int colon = trimmed.indexOf(QLatin1Char(':'));
        if (colon > 0) {
            if (blocks.isEmpty()) continue;
            blocks.last().attrs.insert(trimmed.left(colon).trimmed(),
                                       trimmed.mid(colon + 1).trimmed());
        } else {
            blocks.push_back(Block{trimmed, {}});
        }
    }

    QString currentPage;
    bool currentPageLoaded = false;
    QImage pageImage;
    bool loadFailure = false;

    for (const Block& block : blocks) {
        const bool isPage = block.attrs.contains(QStringLiteral("format")) ||
                            block.attrs.contains(QStringLiteral("filter")) ||
                            block.attrs.contains(QStringLiteral("pma")) ||
                            block.attrs.contains(QStringLiteral("repeat"));
        if (isPage) {
            currentPage = block.name;
            currentPage = currentPage.replace(QLatin1Char('\\'), QLatin1Char('/'));
            pageImage = QImage(atlasDir.filePath(currentPage));
            currentPageLoaded = !pageImage.isNull();
            if (!currentPageLoaded) loadFailure = true;
            continue;
        }

        if (!currentPageLoaded) continue;

        // Region block.
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
        int originalWidth = 0;
        int originalHeight = 0;
        int offsetX = 0;
        int offsetY = 0;
        bool rotated = false;

        auto readTuple = [&block](const char* key, int* a, int* b) {
            auto it = block.attrs.constFind(QLatin1String(key));
            if (it == block.attrs.cend()) return false;
            const QStringList tuple = it.value().split(QLatin1Char(','), Qt::SkipEmptyParts);
            if (tuple.size() < 2) return false;
            *a = tuple.at(0).trimmed().toInt();
            *b = tuple.at(1).trimmed().toInt();
            return true;
        };

        auto rotateIt = block.attrs.constFind(QStringLiteral("rotate"));
        if (rotateIt != block.attrs.cend()) rotated = rotateIt.value() == QLatin1String("true");
        if (!readTuple("xy", &x, &y)) continue;
        if (!readTuple("size", &width, &height)) continue;
        if (!readTuple("orig", &originalWidth, &originalHeight)) {
            originalWidth = width;
            originalHeight = height;
        }
        if (!readTuple("offset", &offsetX, &offsetY)) {
            offsetX = 0;
            offsetY = 0;
        }
        if (width <= 0 || height <= 0) continue;

        SpineAtlasRegion region;
        region.name = block.name;
        region.width = width;
        region.height = height;
        region.originalWidth = originalWidth > 0 ? originalWidth : width;
        region.originalHeight = originalHeight > 0 ? originalHeight : height;
        region.offsetX = offsetX;
        region.offsetY = offsetY;
        region.rotated = rotated;

        if (rotated) {
            // Spine's atlas packer stores a "rotate: true" region rotated 90
            // degrees counter-clockwise, occupying (x, y, height, width) on the
            // page. Rotating it clockwise recovers the upright (width, height)
            // image; the opposite direction leaves the artwork 180 degrees off.
            const QImage packed = pageImage.copy(x, y, height, width);
            region.image = packed.isNull()
                               ? QImage()
                               : packed.transformed(QTransform().rotate(90),
                                                    Qt::FastTransformation);
        } else {
            region.image = pageImage.copy(x, y, width, height);
        }
        if (region.image.isNull()) continue;
        skeleton->regions.insert(block.name, region);
    }

    if (skeleton->regions.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("图集未解析出任何区域：%1").arg(atlasPath);
        return false;
    }
    if (loadFailure && errorOut) {
        *errorOut = QStringLiteral("图集页面图片加载失败：%1").arg(atlasPath);
        return false;
    }
    return true;
}

QImage tintRegionImage(const SpineAtlasRegion& region, const QColor& tint) {
    const QRgb key = qRgb(tint.red(), tint.green(), tint.blue());
    if (key == qRgb(255, 255, 255)) return region.image;

    auto cached = region.tintCache.find(key);
    if (cached != region.tintCache.end()) return cached.value();

    QImage tinted = region.image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int r = tint.red();
    const int g = tint.green();
    const int b = tint.blue();
    for (int y = 0; y < tinted.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(tinted.scanLine(y));
        for (int x = 0; x < tinted.width(); ++x) {
            const QRgb px = line[x];
            line[x] = qRgba((qRed(px) * r) / 255, (qGreen(px) * g) / 255,
                            (qBlue(px) * b) / 255, qAlpha(px));
        }
    }
    if (region.tintCache.size() > 32) region.tintCache.clear();
    region.tintCache.insert(key, tinted);
    return tinted;
}

QColor multiplyColor(const QColor& a, const QColor& b) {
    return QColor((a.red() * b.red()) / 255, (a.green() * b.green()) / 255,
                  (a.blue() * b.blue()) / 255, 255);
}

// Affine transform mapping the source triangle onto the destination triangle.
// QTransform::quadToQuad rejects degenerate quads, which triangles are when the
// fourth point simply repeats the first, so mesh triangles need their own solve.
bool triangleTransform(const QPointF& s0, const QPointF& s1, const QPointF& s2,
                       const QPointF& d0, const QPointF& d1, const QPointF& d2,
                       QTransform* out) {
    const double e1x = s1.x() - s0.x();
    const double e1y = s1.y() - s0.y();
    const double e2x = s2.x() - s0.x();
    const double e2y = s2.y() - s0.y();
    const double det = e1x * e2y - e1y * e2x;
    if (std::abs(det) < 1e-9) return false;
    const double d1x = d1.x() - d0.x();
    const double d1y = d1.y() - d0.y();
    const double d2x = d2.x() - d0.x();
    const double d2y = d2.y() - d0.y();
    const double m11 = (e2y * d1x - e1y * d2x) / det;
    const double m12 = (e2y * d1y - e1y * d2y) / det;
    const double m21 = (-e2x * d1x + e1x * d2x) / det;
    const double m22 = (-e2x * d1y + e1x * d2y) / det;
    const double dx = d0.x() - (m11 * s0.x() + m21 * s0.y());
    const double dy = d0.y() - (m12 * s0.x() + m22 * s0.y());
    *out = QTransform(m11, m12, m21, m22, dx, dy);
    return true;
}

QPainter::CompositionMode blendMode(const QString& blend) {
    if (blend == QLatin1String("additive")) return QPainter::CompositionMode_Plus;
    if (blend == QLatin1String("multiply")) return QPainter::CompositionMode_Multiply;
    if (blend == QLatin1String("screen")) return QPainter::CompositionMode_Screen;
    return QPainter::CompositionMode_SourceOver;
}

} // namespace

const SpineAnimation* SpineSkeleton::animation(const QString& name) const {
    auto it = animations.constFind(name);
    return it == animations.cend() ? nullptr : &it.value();
}

const SpineAtlasRegion* SpineSkeleton::region(const QString& name) const {
    auto it = regions.constFind(name);
    return it == regions.cend() ? nullptr : &it.value();
}

const SpineAttachment* SpineSkeleton::attachment(const QString& skinName,
                                                 const QString& slotName,
                                                 const QString& attachmentName) const {
    auto lookup = [&](const QString& skin) -> const SpineAttachment* {
        auto skinIt = skins.constFind(skin);
        if (skinIt == skins.cend()) return nullptr;
        auto slotIt = skinIt.value().constFind(slotName);
        if (slotIt == skinIt.value().cend()) return nullptr;
        auto attIt = slotIt.value().constFind(attachmentName);
        return attIt == slotIt.value().cend() ? nullptr : &attIt.value();
    };
    if (const SpineAttachment* att = lookup(skinName)) return att;
    if (skinName != QLatin1String("default")) return lookup(QStringLiteral("default"));
    return nullptr;
}

QString SpineSkeleton::firstAnimation() const {
    return animationNames.isEmpty() ? QString() : animationNames.first();
}

std::unique_ptr<SpineSkeleton> loadSpineSkeleton(const QString& jsonPath, QString* errorOut) {
    auto fail = [&](const QString& message) -> std::unique_ptr<SpineSkeleton> {
        if (errorOut) *errorOut = message;
        return nullptr;
    };

    QFile file(jsonPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(QStringLiteral("无法打开 Spine JSON：%1").arg(jsonPath));
    }
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (!document.isObject()) {
        return fail(QStringLiteral("Spine JSON 解析失败：%1").arg(parseError.errorString()));
    }
    const QJsonObject root = document.object();
    if (!root.contains(QStringLiteral("skeleton")) ||
        !root.value(QStringLiteral("skeleton")).isObject()) {
        return fail(QStringLiteral("不是有效的 Spine JSON（缺少 skeleton 字段）"));
    }
    if (root.value(QStringLiteral("skins")).isArray()) {
        return fail(QStringLiteral("暂不支持 Spine 4.x JSON，请导出 3.x 版本"));
    }

    auto skeleton = std::make_unique<SpineSkeleton>();
    skeleton->jsonPath = jsonPath;

    const QJsonObject skeletonObj = root.value(QStringLiteral("skeleton")).toObject();
    skeleton->version = jsonString(skeletonObj, "spine");
    skeleton->width = jsonNumber(skeletonObj, "width", 0.0);
    skeleton->height = jsonNumber(skeletonObj, "height", 0.0);

    // Bones
    const QJsonArray bones = root.value(QStringLiteral("bones")).toArray();
    for (const QJsonValue& value : bones) {
        const QJsonObject obj = value.toObject();
        SpineBone bone;
        bone.name = jsonString(obj, "name");
        bone.parent = -1;
        bone.transformMode = jsonString(obj, "transform", QStringLiteral("normal"));
        const QString parentName = jsonString(obj, "parent");
        if (!parentName.isEmpty()) {
            auto parentIt = skeleton->boneIndex.constFind(parentName);
            if (parentIt != skeleton->boneIndex.cend()) bone.parent = parentIt.value();
        }
        bone.x = jsonNumber(obj, "x", 0.0);
        bone.y = jsonNumber(obj, "y", 0.0);
        bone.rotation = jsonNumber(obj, "rotation", 0.0);
        bone.scaleX = jsonNumber(obj, "scaleX", 1.0);
        bone.scaleY = jsonNumber(obj, "scaleY", 1.0);
        bone.shearX = jsonNumber(obj, "shearX", 0.0);
        bone.shearY = jsonNumber(obj, "shearY", 0.0);
        skeleton->boneIndex.insert(bone.name, static_cast<int>(skeleton->bones.size()));
        skeleton->bones.push_back(bone);
    }

    // Slots
    const QJsonArray slotArray = root.value(QStringLiteral("slots")).toArray();
    for (const QJsonValue& value : slotArray) {
        const QJsonObject obj = value.toObject();
        SpineSlot slot;
        slot.name = jsonString(obj, "name");
        slot.boneName = jsonString(obj, "bone");
        auto boneIt = skeleton->boneIndex.constFind(slot.boneName);
        slot.bone = boneIt == skeleton->boneIndex.cend() ? -1 : boneIt.value();
        slot.attachment = jsonString(obj, "attachment");
        slot.color = parseColor(jsonString(obj, "color"), QColor(255, 255, 255, 255));
        slot.blend = jsonString(obj, "blend", QStringLiteral("normal"));
        skeleton->slotIndex.insert(slot.name, static_cast<int>(skeleton->slotList.size()));
        skeleton->slotList.push_back(slot);
    }

    // Skins -> slots -> attachments
    const QJsonObject skins = root.value(QStringLiteral("skins")).toObject();
    for (auto skinIt = skins.constBegin(); skinIt != skins.constEnd(); ++skinIt) {
        const QJsonObject skinObj = skinIt.value().toObject();
        QHash<QString, QHash<QString, SpineAttachment>> slotMap;
        for (auto slotIt = skinObj.constBegin(); slotIt != skinObj.constEnd(); ++slotIt) {
            const QJsonObject attsObj = slotIt.value().toObject();
            QHash<QString, SpineAttachment> atts;
            for (auto attIt = attsObj.constBegin(); attIt != attsObj.constEnd(); ++attIt) {
                atts.insert(attIt.key(), parseAttachment(attIt.key(), attIt.value().toObject()));
            }
            slotMap.insert(slotIt.key(), atts);
        }
        skeleton->skins.insert(skinIt.key(), slotMap);
        skeleton->skinNames.push_back(skinIt.key());
    }
    skeleton->skinNames.sort(Qt::CaseInsensitive);
    if (!skeleton->skins.contains(QStringLiteral("default")) && !skeleton->skinNames.isEmpty()) {
        // Nothing to reorder: the combo box shows "default" first when present.
    }

    for (auto skinIt = skeleton->skins.begin(); skinIt != skeleton->skins.end(); ++skinIt) {
        for (auto slotIt = skinIt.value().begin(); slotIt != skinIt.value().end(); ++slotIt) {
            for (auto attIt = slotIt.value().begin(); attIt != slotIt.value().end(); ++attIt) {
                if (attIt.value().kind == SpineAttachment::Kind::Skipped &&
                    !attIt.value().linkedParent.isEmpty()) {
                    resolveLinkedMesh(*skeleton, skinIt.key(), slotIt.key(), attIt.key(), 0);
                }
            }
        }
    }

    // Animations
    const QJsonObject animations = root.value(QStringLiteral("animations")).toObject();
    for (auto animIt = animations.constBegin(); animIt != animations.constEnd(); ++animIt) {
        const QJsonObject obj = animIt.value().toObject();
        SpineAnimation anim;
        anim.name = animIt.key();

        const QJsonObject boneObj = obj.value(QStringLiteral("bones")).toObject();
        for (auto boneIt = boneObj.constBegin(); boneIt != boneObj.constEnd(); ++boneIt) {
            const QJsonObject timelines = boneIt.value().toObject();
            SpineBoneTimeline timeline;
            timeline.rotate = parseRotateKeys(timelines.value(QStringLiteral("rotate")).toArray());
            timeline.translate =
                parseVecKeys(timelines.value(QStringLiteral("translate")).toArray(), "x", "y");
            timeline.scale =
                parseVecKeys(timelines.value(QStringLiteral("scale")).toArray(), "x", "y", 1.0);
            timeline.shear = parseVecKeys(timelines.value(QStringLiteral("shear")).toArray(), "x", "y");

            if (!timeline.rotate.isEmpty()) {
                anim.duration = std::max(anim.duration, timeline.rotate.last().time);
            }
            for (const auto* keys : {&timeline.translate, &timeline.scale, &timeline.shear}) {
                if (!keys->isEmpty()) anim.duration = std::max(anim.duration, keys->last().time);
            }
            anim.bones.insert(boneIt.key(), timeline);
        }

        const QJsonObject slotObj = obj.value(QStringLiteral("slots")).toObject();
        for (auto slotIt = slotObj.constBegin(); slotIt != slotObj.constEnd(); ++slotIt) {
            const QJsonObject timelines = slotIt.value().toObject();
            SpineSlotTimeline timeline;
            timeline.attachment =
                parseAttachmentKeys(timelines.value(QStringLiteral("attachment")).toArray());
            timeline.color = parseColorKeys(timelines.value(QStringLiteral("color")).toArray());
            if (!timeline.attachment.isEmpty()) {
                anim.duration = std::max(anim.duration, timeline.attachment.last().time);
            }
            if (!timeline.color.isEmpty()) {
                anim.duration = std::max(anim.duration, timeline.color.last().time);
            }
            anim.slotTimelines.insert(slotIt.key(), timeline);
        }

        // Spine 3.x exports drawOrder either as an array of keyframes or as an
        // object holding an "offsets" array; accept both spellings.
        QJsonArray offsets;
        const QJsonValue drawOrderValue = obj.value(QStringLiteral("drawOrder"));
        if (drawOrderValue.isArray()) {
            offsets = drawOrderValue.toArray();
        } else if (drawOrderValue.isObject()) {
            offsets = drawOrderValue.toObject().value(QStringLiteral("offsets")).toArray();
        }
        anim.hasDrawOrder = !offsets.isEmpty();
        for (const QJsonValue& value : offsets) {
            const QJsonObject keyObj = value.toObject();
            SpineDrawOrderKey key;
            key.time = jsonNumber(keyObj, "time", 0.0);
            const QJsonArray items = keyObj.value(QStringLiteral("offsets")).toArray();
            for (const QJsonValue& itemValue : items) {
                const QJsonObject item = itemValue.toObject();
                const QString slotName = jsonString(item, "slot");
                auto slotIt = skeleton->slotIndex.constFind(slotName);
                if (slotIt == skeleton->slotIndex.cend()) continue;
                SpineDrawOrderOffset offset;
                offset.slot = slotIt.value();
                offset.offset = item.value(QStringLiteral("offset")).toInt();
                key.offsets.push_back(offset);
            }
            if (!key.offsets.isEmpty()) anim.drawOrder.push_back(key);
            anim.duration = std::max(anim.duration, key.time);
        }
        std::sort(anim.drawOrder.begin(), anim.drawOrder.end(),
                  [](const SpineDrawOrderKey& a, const SpineDrawOrderKey& b) {
                      return a.time < b.time;
                  });
        if (!anim.drawOrder.isEmpty()) anim.hasDrawOrder = true;

        // Spine 3.x keyed events: { time, name, int?, float?, string?, volume? }.
        const QJsonArray eventArray = obj.value(QStringLiteral("events")).toArray();
        for (const QJsonValue& value : eventArray) {
            const QJsonObject eventObj = value.toObject();
            SpineEvent event;
            event.time = jsonNumber(eventObj, "time", 0.0);
            event.name = jsonString(eventObj, "name");
            event.intValue = eventObj.value(QStringLiteral("int")).toInt();
            event.floatValue = jsonNumber(eventObj, "float", 0.0);
            event.stringValue = jsonString(eventObj, "string");
            event.volume = jsonNumber(eventObj, "volume", 1.0);
            anim.events.push_back(event);
            // Events are part of the animation length in the Spine runtime.
            anim.duration = std::max(anim.duration, event.time);
        }
        std::sort(anim.events.begin(), anim.events.end(),
                  [](const SpineEvent& a, const SpineEvent& b) { return a.time < b.time; });

        skeleton->animations.insert(anim.name, anim);
        skeleton->animationNames.push_back(anim.name);
    }
    skeleton->animationNames.sort(Qt::CaseInsensitive);

    // Atlas: Spine expects a sibling file with the same base name.
    const QFileInfo jsonInfo(jsonPath);
    const QString atlasPath = jsonInfo.absoluteDir().filePath(jsonInfo.completeBaseName() +
                                                              QStringLiteral(".atlas"));
    if (!QFileInfo::exists(atlasPath)) {
        return fail(QStringLiteral("未找到同名图集文件：%1").arg(atlasPath));
    }
    skeleton->atlasPath = atlasPath;
    QString atlasError;
    if (!parseAtlas(atlasPath, skeleton.get(), &atlasError)) {
        return fail(atlasError);
    }

    skeleton->loaded = true;
    return skeleton;
}

SpineRenderResult renderSpine(QPainter& painter,
                              const SpineSkeleton& skeleton,
                              const SpineRenderOptions& options) {
    SpineRenderResult result;

    const SpineAnimation* animation = nullptr;
    if (!skeleton.animationNames.isEmpty()) {
        if (!options.animation.isEmpty()) animation = skeleton.animation(options.animation);
        if (!animation) animation = skeleton.animation(skeleton.firstAnimation());
    }
    const double duration = animation ? animation->duration : 0.0;
    result.duration = duration;

    double time = 0.0;
    if (animation && duration > 0.0) {
        if (options.loop) {
            time = std::fmod(std::max(0.0, options.elapsedSeconds), duration);
            result.animating = true;
        } else {
            time = std::clamp(options.elapsedSeconds, 0.0, duration);
            result.animating = options.elapsedSeconds < duration;
        }
    }

    QString skinName = options.skin;
    if (skinName.isEmpty() || !skeleton.skins.contains(skinName)) {
        skinName = skeleton.skins.contains(QStringLiteral("default"))
                       ? QStringLiteral("default")
                       : (skeleton.skinNames.isEmpty() ? QString() : skeleton.skinNames.first());
    }

    if (skeleton.bones.isEmpty()) return result;

    // --- Bone world transforms ------------------------------------------------
    QVector<QTransform> boneWorld(skeleton.bones.size());
    QVector<char> evaluated(skeleton.bones.size(), 0);

    std::function<QTransform(int)> evaluate = [&](int index) -> QTransform {
        if (index < 0 || index >= skeleton.bones.size()) return QTransform();
        if (evaluated[index]) return boneWorld[index];
        evaluated[index] = 1;

        const SpineBone& bone = skeleton.bones[index];
        double x = bone.x;
        double y = bone.y;
        double rotation = bone.rotation;
        double scaleX = bone.scaleX;
        double scaleY = bone.scaleY;
        double shearX = bone.shearX;
        double shearY = bone.shearY;

        if (animation) {
            auto boneIt = animation->bones.constFind(bone.name);
            if (boneIt != animation->bones.cend()) {
                const SpineBoneTimeline& timeline = boneIt.value();
                double value = 0.0;
                double vx = 0.0;
                double vy = 0.0;
                if (sampleRotate(timeline.rotate, time, &value)) rotation += value;
                if (sampleVec(timeline.translate, time, &vx, &vy)) {
                    x += vx;
                    y += vy;
                }
                if (sampleVec(timeline.scale, time, &vx, &vy)) {
                    scaleX *= vx;
                    scaleY *= vy;
                }
                if (sampleVec(timeline.shear, time, &vx, &vy)) {
                    shearX += vx;
                    shearY += vy;
                }
            }
        }

        const double rotationY = rotation + 90.0 + shearY;
        const double la = std::cos(degToRad(rotation + shearX)) * scaleX;
        const double lb = std::cos(degToRad(rotationY)) * scaleY;
        const double lc = std::sin(degToRad(rotation + shearX)) * scaleX;
        const double ld = std::sin(degToRad(rotationY)) * scaleY;

        QTransform world;
        if (bone.parent >= 0) {
            const QTransform parent = evaluate(bone.parent);
            const double pa = parent.m11();
            const double pb = parent.m21();
            const double pc = parent.m12();
            const double pd = parent.m22();
            const double wx = pa * x + pb * y + parent.dx();
            const double wy = pc * x + pd * y + parent.dy();
            const QString& mode = bone.transformMode;
            if (mode == QLatin1String("onlyTranslation")) {
                world = spineMatrix(la, lb, lc, ld, wx, wy);
            } else if (mode == QLatin1String("noRotationOrReflection")) {
                // Keeps the parent's scale axes without inheriting its rotation.
                double scale = pa * pa + pc * pc;
                double qa = pa;
                double qb = pb;
                double qc = pc;
                double qd = pd;
                double parentRotation;
                if (scale > 0.0001) {
                    scale = std::abs(pa * pd - pb * pc) / scale;
                    qb = pc * scale;
                    qd = pa * scale;
                    parentRotation = std::atan2(pc, pa) * 180.0 / kPi;
                } else {
                    qa = 0.0;
                    qc = 0.0;
                    parentRotation = 90.0 - std::atan2(pd, pb) * 180.0 / kPi;
                }
                const double rx = rotation + shearX - parentRotation;
                const double ry = rotation + shearY - parentRotation + 90.0;
                const double rla = std::cos(degToRad(rx)) * scaleX;
                const double rlb = std::cos(degToRad(ry)) * scaleY;
                const double rlc = std::sin(degToRad(rx)) * scaleX;
                const double rld = std::sin(degToRad(ry)) * scaleY;
                world = spineMatrix(qa * rla - qb * rlc, qa * rlb - qb * rld,
                                    qc * rla + qd * rlc, qc * rlb + qd * rld, wx, wy);
            } else if (mode == QLatin1String("noScale") ||
                       mode == QLatin1String("noScaleOrReflection")) {
                const double cosine = std::cos(degToRad(rotation));
                const double sine = std::sin(degToRad(rotation));
                double za = pa * cosine + pb * sine;
                double zc = pc * cosine + pd * sine;
                double scale = std::sqrt(za * za + zc * zc);
                if (scale > 0.00001) scale = 1.0 / scale;
                za *= scale;
                zc *= scale;
                scale = std::sqrt(za * za + zc * zc);
                const double r = kPi / 2.0 + std::atan2(zc, za);
                double zb = std::cos(r) * scale;
                double zd = std::sin(r) * scale;
                const double nla = std::cos(degToRad(shearX)) * scaleX;
                const double nlb = std::cos(degToRad(90.0 + shearY)) * scaleY;
                const double nlc = std::sin(degToRad(shearX)) * scaleX;
                const double nld = std::sin(degToRad(90.0 + shearY)) * scaleY;
                const bool reflection = mode == QLatin1String("noScaleOrReflection")
                                            ? false
                                            : (pa * pd - pb * pc < 0.0);
                if (reflection) {
                    zb = -zb;
                    zd = -zd;
                }
                world = spineMatrix(za * nla + zb * nlc, za * nlb + zb * nld,
                                    zc * nla + zd * nlc, zc * nlb + zd * nld, wx, wy);
            } else {
                world = spineMatrix(pa * la + pb * lc, pa * lb + pb * ld, pc * la + pd * lc,
                                    pc * lb + pd * ld, wx, wy);
            }
        } else {
            world = spineMatrix(la, lb, lc, ld, x, y);
        }
        boneWorld[index] = world;
        return world;
    };

    for (int i = 0; i < skeleton.bones.size(); ++i) evaluate(i);

    // --- Draw order -----------------------------------------------------------
    QVector<int> drawOrder(skeleton.slotList.size());
    std::iota(drawOrder.begin(), drawOrder.end(), 0);
    if (animation && animation->hasDrawOrder) {
        if (const SpineDrawOrderKey* key = sampleDrawOrder(animation->drawOrder, time)) {
            for (const SpineDrawOrderOffset& offset : key->offsets) {
                const int from = drawOrder.indexOf(offset.slot);
                if (from < 0) continue;
                drawOrder.removeAt(from);
                const int target = std::clamp(offset.slot + offset.offset, 0, static_cast<int>(drawOrder.size()));
                drawOrder.insert(target, offset.slot);
            }
        }
    }

    painter.save();
    const QTransform baseTransform = painter.transform();

    for (int slotIndex : drawOrder) {
        if (slotIndex < 0 || slotIndex >= skeleton.slotList.size()) continue;
        const SpineSlot& slot = skeleton.slotList[slotIndex];

        QString attachmentName = slot.attachment;
        QColor slotColor = slot.color;
        if (animation) {
            auto slotIt = animation->slotTimelines.constFind(slot.name);
            if (slotIt != animation->slotTimelines.cend()) {
                QString name;
                if (sampleAttachment(slotIt.value().attachment, time, &name)) attachmentName = name;
                QColor color;
                if (sampleColor(slotIt.value().color, time, &color)) slotColor = color;
            }
        }
        if (attachmentName.isEmpty()) continue;

        const SpineAttachment* attachment =
            skeleton.attachment(skinName, slot.name, attachmentName);
        if (!attachment || attachment->kind == SpineAttachment::Kind::Skipped) continue;

        const QString regionName = attachment->path.isEmpty() ? attachment->name
                                                              : attachment->path;
        const SpineAtlasRegion* region = skeleton.region(regionName);
        if (!region || region->image.isNull()) continue;

        const QColor tint = multiplyColor(slotColor, options.tint);
        const double alpha = slotColor.alphaF() * options.tint.alphaF() *
                             std::clamp(options.opacity, 0.0, 1.0);
        if (alpha <= 0.001) continue;

        const QImage image = tintRegionImage(*region, tint);
        painter.setOpacity(alpha);
        painter.setCompositionMode(blendMode(slot.blend));

        if (attachment->kind == SpineAttachment::Kind::Region) {
            const double regionWidth = attachment->width > 0.0
                                           ? attachment->width
                                           : (region->originalWidth > 0 ? region->originalWidth
                                                                        : region->width);
            const double regionHeight = attachment->height > 0.0
                                            ? attachment->height
                                            : (region->originalHeight > 0 ? region->originalHeight
                                                                          : region->height);
            const double baseWidth =
                region->originalWidth > 0 ? region->originalWidth : region->width;
            const double baseHeight =
                region->originalHeight > 0 ? region->originalHeight : region->height;
            if (baseWidth <= 0.0 || baseHeight <= 0.0) continue;

            const double scaleX = attachment->scaleX;
            const double scaleY = attachment->scaleY;
            const double regionScaleX = regionWidth / baseWidth * scaleX;
            const double regionScaleY = regionHeight / baseHeight * scaleY;

            const double localX =
                -regionWidth / 2.0 * scaleX + region->offsetX * regionScaleX;
            const double localY =
                -regionHeight / 2.0 * scaleY + region->offsetY * regionScaleY;
            const double localX2 = localX + region->width * regionScaleX;
            const double localY2 = localY + region->height * regionScaleY;

            const double radians = degToRad(attachment->rotation);
            const double cosine = std::cos(radians);
            const double sine = std::sin(radians);
            const auto rotatePoint = [&](double px, double py) {
                return QPointF(px * cosine - py * sine + attachment->x,
                               py * cosine + px * sine + attachment->y);
            };

            const QPointF bottomLeft = rotatePoint(localX, localY);
            const QPointF topLeft = rotatePoint(localX, localY2);
            const QPointF topRight = rotatePoint(localX2, localY2);
            const QPointF bottomRight = rotatePoint(localX2, localY);

            if (slot.bone < 0 || slot.bone >= boneWorld.size()) continue;
            const QTransform boneTransform = boneWorld[slot.bone];

            QPolygonF source;
            source << QPointF(0.0, 0.0) << QPointF(image.width(), 0.0)
                   << QPointF(image.width(), image.height())
                   << QPointF(0.0, image.height());
            QPolygonF destination;
            destination << topLeft << topRight << bottomRight << bottomLeft;

            QTransform quad;
            if (!QTransform::quadToQuad(source, destination, quad)) continue;
            painter.setTransform(quad * boneTransform * baseTransform);
            painter.drawImage(QPointF(0.0, 0.0), image);
            ++result.drawnSlots;
        } else if (attachment->kind == SpineAttachment::Kind::Mesh) {
            if (slot.bone < 0 || slot.bone >= boneWorld.size()) continue;
            if (attachment->meshVertices.isEmpty() ||
                attachment->uvs.size() != attachment->meshVertices.size() * 2) {
                continue;
            }

            QVector<QPointF> worldVertices;
            worldVertices.reserve(attachment->meshVertices.size());
            for (const SpineMeshVertex& vertex : attachment->meshVertices) {
                QPointF position(0.0, 0.0);
                for (const SpineMeshInfluence& influence : vertex.influences) {
                    if (influence.bone >= 0 && influence.bone < boneWorld.size()) {
                        const QPointF local = boneWorld[influence.bone].map(
                            QPointF(influence.x, influence.y));
                        position += local * influence.weight;
                    } else if (influence.bone < 0) {
                        position += boneWorld[slot.bone].map(QPointF(influence.x, influence.y)) *
                                    influence.weight;
                    }
                }
                worldVertices.push_back(position);
            }

            for (int t = 0; t + 2 < attachment->triangles.size(); t += 3) {
                const int i0 = attachment->triangles.at(t);
                const int i1 = attachment->triangles.at(t + 1);
                const int i2 = attachment->triangles.at(t + 2);
                if (i0 < 0 || i1 < 0 || i2 < 0 || i0 >= worldVertices.size() ||
                    i1 >= worldVertices.size() || i2 >= worldVertices.size()) {
                    continue;
                }
                const QPointF source0(attachment->uvs.at(i0 * 2) * image.width(),
                                      attachment->uvs.at(i0 * 2 + 1) * image.height());
                const QPointF source1(attachment->uvs.at(i1 * 2) * image.width(),
                                      attachment->uvs.at(i1 * 2 + 1) * image.height());
                const QPointF source2(attachment->uvs.at(i2 * 2) * image.width(),
                                      attachment->uvs.at(i2 * 2 + 1) * image.height());

                QTransform triangle;
                if (!triangleTransform(source0, source1, source2, worldVertices.at(i0),
                                       worldVertices.at(i1), worldVertices.at(i2), &triangle)) {
                    continue;
                }

                painter.save();
                painter.setTransform(triangle * baseTransform);
                QPainterPath clip;
                clip.addPolygon(QPolygonF() << source0 << source1 << source2);
                painter.setClipPath(clip, Qt::IntersectClip);
                painter.drawImage(QPointF(0.0, 0.0), image);
                painter.restore();
            }
            ++result.drawnSlots;
        }
    }

    painter.restore();
    return result;
}

} // namespace csdstudio::renderer
