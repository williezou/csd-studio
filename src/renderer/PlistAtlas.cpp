#include "renderer/PlistAtlas.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QRegularExpression>
#include <QTransform>
#include <QXmlStreamReader>

namespace csdstudio::renderer {

namespace {

QVector<int> parseBraceInts(const QString& text) {
    QVector<int> values;
    static const QRegularExpression re(QStringLiteral("-?\\d+"));
    auto it = re.globalMatch(text);
    while (it.hasNext()) values.push_back(it.next().captured(0).toInt());
    return values;
}

} // namespace

QString normalizePlistFrameKey(const QString& key) {
    QString out = key;
    out.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (out.startsWith(QLatin1Char('/'))) out.remove(0, 1);
    return out;
}

bool loadPlistAtlas(const QString& absolutePlistPath,
                    PlistAtlas* atlas,
                    QString* errorOut,
                    bool loadTexture) {
    if (!atlas) return false;
    *atlas = PlistAtlas{};
    if (absolutePlistPath.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("图集 plist 路径为空。");
        return false;
    }

    QFile file(absolutePlistPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorOut) {
            *errorOut = QStringLiteral("无法读取图集 plist：%1").arg(file.errorString());
        }
        return false;
    }

    QXmlStreamReader xml(&file);
    QString textureFileName;
    QString topSection;
    QString currentFrameName;
    QString currentPropKey;
    PlistFrame currentFrame;
    int dictDepth = 0;

    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QString tag = xml.name().toString();
            if (tag == QLatin1String("dict")) {
                ++dictDepth;
                if (dictDepth == 3 && topSection == QLatin1String("frames")) {
                    currentFrame = PlistFrame{};
                }
            } else if (tag == QLatin1String("key")) {
                const QString key = xml.readElementText();
                if (dictDepth == 1) {
                    topSection = key;
                } else if (dictDepth == 2 && topSection == QLatin1String("frames")) {
                    currentFrameName = key;
                } else if (dictDepth >= 2 && topSection == QLatin1String("metadata")) {
                    currentPropKey = key;
                } else if (dictDepth == 3 && topSection == QLatin1String("frames")) {
                    currentPropKey = key;
                }
            } else if (dictDepth == 2 && topSection == QLatin1String("metadata") &&
                       tag == QLatin1String("string")) {
                const QString value = xml.readElementText();
                if (currentPropKey == QLatin1String("realTextureFileName") ||
                    (currentPropKey == QLatin1String("textureFileName") &&
                     textureFileName.isEmpty())) {
                    textureFileName = value;
                }
            } else if (dictDepth == 3 && topSection == QLatin1String("frames")) {
                if (tag == QLatin1String("string")) {
                    const QString value = xml.readElementText();
                    if (currentPropKey == QLatin1String("frame") ||
                        currentPropKey == QLatin1String("textureRect")) {
                        const QVector<int> v = parseBraceInts(value);
                        if (v.size() >= 4) currentFrame.rect = QRect(v[0], v[1], v[2], v[3]);
                    } else if (currentPropKey == QLatin1String("offset") ||
                               currentPropKey == QLatin1String("spriteOffset")) {
                        const QVector<int> v = parseBraceInts(value);
                        if (v.size() >= 2) currentFrame.offset = QPoint(v[0], v[1]);
                    } else if (currentPropKey == QLatin1String("sourceSize") ||
                               currentPropKey == QLatin1String("spriteSourceSize")) {
                        const QVector<int> v = parseBraceInts(value);
                        if (v.size() >= 2) currentFrame.sourceSize = QSize(v[0], v[1]);
                    }
                } else if (tag == QLatin1String("true") || tag == QLatin1String("false")) {
                    if (currentPropKey == QLatin1String("rotated") ||
                        currentPropKey == QLatin1String("textureRotated")) {
                        currentFrame.rotated = tag == QLatin1String("true");
                    }
                }
            }
        } else if (xml.isEndElement()) {
            if (xml.name() == QLatin1String("dict")) {
                if (dictDepth == 3 && topSection == QLatin1String("frames") &&
                    !currentFrameName.isEmpty()) {
                    currentFrame.name = normalizePlistFrameKey(currentFrameName);
                    if (!currentFrame.sourceSize.isValid() || currentFrame.sourceSize.isEmpty()) {
                        currentFrame.sourceSize = currentFrame.rect.size();
                    }
                    atlas->frames.push_back(currentFrame);
                }
                --dictDepth;
            }
        }
    }

    if (xml.hasError()) {
        if (errorOut) {
            *errorOut = QStringLiteral("图集 plist 解析失败（第 %1 行）：%2")
                            .arg(xml.lineNumber())
                            .arg(xml.errorString());
        }
        // Do not hand back partially parsed frames on failure.
        *atlas = PlistAtlas{};
        return false;
    }

    atlas->textureFileName = textureFileName;
    atlas->frameIndex.reserve(static_cast<size_t>(atlas->frames.size()));
    for (int i = 0; i < atlas->frames.size(); ++i) {
        atlas->frameIndex.emplace(atlas->frames[i].name.toStdString(), i);
    }
    const QFileInfo plistInfo(absolutePlistPath);
    const QString textureName = textureFileName.isEmpty()
                                    ? plistInfo.completeBaseName() + QStringLiteral(".png")
                                    : textureFileName;
    const QString texturePath = QDir(plistInfo.absolutePath()).filePath(textureName);
    if (loadTexture) {
        atlas->image = QImage(texturePath);
    }
    return true;
}

bool plistHasFrames(const QString& absolutePlistPath) {
    QFile file(absolutePlistPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return false;

    QXmlStreamReader xml(&file);
    int dictDepth = 0;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QString tag = xml.name().toString();
            if (tag == QLatin1String("dict")) {
                ++dictDepth;
            } else if (tag == QLatin1String("key") && dictDepth == 1) {
                if (xml.readElementText() == QLatin1String("frames")) return true;
            }
        } else if (xml.isEndElement() && xml.name() == QLatin1String("dict")) {
            --dictDepth;
        }
    }
    return false;
}

const PlistFrame* findPlistFrame(const PlistAtlas& atlas, const QString& frameKey) {
    const QString key = normalizePlistFrameKey(frameKey);
    if (key.isEmpty()) return nullptr;

    const auto exact = atlas.frameIndex.find(key.toStdString());
    if (exact != atlas.frameIndex.end()) {
        return &atlas.frames[exact->second];
    }

    // Also try the basename, mirroring the engine's fallback for keys that
    // include a subdirectory.
    const int slash = key.lastIndexOf(QLatin1Char('/'));
    if (slash >= 0) {
        const QString base = key.mid(slash + 1);
        const auto fallback = atlas.frameIndex.find(base.toStdString());
        if (fallback != atlas.frameIndex.end()) {
            return &atlas.frames[fallback->second];
        }
    }
    return nullptr;
}

QImage reconstructPlistFrame(const PlistAtlas& atlas, const PlistFrame& frame) {
    if (atlas.image.isNull() || frame.rect.isEmpty()) return {};

    QRect cropRect = frame.rect;
    if (frame.rotated) {
        cropRect.setSize(QSize(frame.rect.height(), frame.rect.width()));
    }
    QImage sub = atlas.image.copy(cropRect);
    if (sub.isNull()) return {};
    if (frame.rotated) {
        QTransform rotateCcW;
        rotateCcW.rotate(-90.0);
        sub = sub.transformed(rotateCcW);
    }

    const QSize finalSize = frame.sourceSize.isValid() && !frame.sourceSize.isEmpty()
                                ? frame.sourceSize
                                : sub.size();
    QImage reconstructed(finalSize, QImage::Format_ARGB32_Premultiplied);
    reconstructed.fill(Qt::transparent);
    QPainter painter(&reconstructed);
    const int drawX = (finalSize.width() - sub.width()) / 2 + frame.offset.x();
    const int drawY = (finalSize.height() - sub.height()) / 2 - frame.offset.y();
    painter.drawImage(drawX, drawY, sub);
    painter.end();
    return reconstructed;
}

} // namespace csdstudio::renderer
