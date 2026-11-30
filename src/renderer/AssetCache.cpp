#include "renderer/AssetCache.h"

#include <QFile>
#include <QFontDatabase>
#include <QPainter>
#include <QRegularExpression>
#include <QTextStream>
#include <QTransform>
#include <QXmlStreamReader>
#include <algorithm>
#include <filesystem>
#include <vector>

namespace csdstudio::renderer {

namespace {

// Parses Cocos/TexturePacker brace notation like "{{12,34},{56,78}}" or "{12,34}"
std::vector<int> parseBraceInts(const QString& s) {
    std::vector<int> nums;
    static const QRegularExpression re(QStringLiteral("-?\\d+"));
    auto it = re.globalMatch(s);
    while (it.hasNext()) {
        nums.push_back(it.next().captured(0).toInt());
    }
    return nums;
}

std::string normalizeFrameKey(const std::string& p) {
    std::string out = p;
    for (char& c : out) {
        if (c == '\\') c = '/';
    }
    while (!out.empty() && out.front() == '/') {
        out.erase(out.begin());
    }
    return out;
}

} // namespace

AssetCache::AssetCache(const csdstudio::core::WorkspacePaths& paths) : paths_(paths) {}

void AssetCache::setWorkspacePaths(const csdstudio::core::WorkspacePaths& paths) {
    paths_ = paths;
    clear();
}

void AssetCache::clear() {
    imageCache_.clear();
    tintedCache_.clear();
    plistCache_.clear();
    bmFontCache_.clear();
    subCsdCache_.clear();
    fontFamilyCache_.clear();
}

QImage AssetCache::getSpriteImage(const csdstudio::core::ResourceSpec& res) {
    if (res.path.empty() || res.type == "Default") {
        return {};
    }
    const std::string cacheKey = res.plist + "|" + res.path;
    auto it = imageCache_.find(cacheKey);
    if (it != imageCache_.end()) {
        return it->second;
    }

    // 1. Try direct unpacked file first (studioWorkspace/cocosstudio/<path> or studioWorkspace/res/<path>)
    auto directFile = paths_.resolveAsset(res.path);
    if (!directFile.empty()) {
        QImage img(QString::fromStdString(directFile.string()));
        if (!img.isNull()) {
            img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            imageCache_.emplace(cacheKey, img);
            return img;
        }
    }

    // 2. Fallback to TexturePacker .plist sub-frame extraction
    if (!res.plist.empty()) {
        if (const ParsedPlist* plist = loadPlist(res.plist)) {
            const std::string normKey = normalizeFrameKey(res.path);
            auto fit = plist->frames.find(normKey);
            if (fit == plist->frames.end()) {
                // Also try basename match
                const auto slash = normKey.find_last_of('/');
                if (slash != std::string::npos) {
                    fit = plist->frames.find(normKey.substr(slash + 1));
                }
            }
            if (fit != plist->frames.end() && !plist->atlasImage.isNull()) {
                const PlistSubFrame& sf = fit->second;
                QRect cropRect = sf.rect;
                if (sf.rotated) {
                    cropRect.setSize(QSize(sf.rect.height(), sf.rect.width()));
                }
                QImage sub = plist->atlasImage.copy(cropRect);
                if (sf.rotated) {
                    QTransform rotCCW;
                    rotCCW.rotate(-90.0);
                    sub = sub.transformed(rotCCW);
                }
                QSize finalSize = sf.sourceSize.isValid() && !sf.sourceSize.isEmpty()
                                      ? sf.sourceSize
                                      : sub.size();
                QImage reconstructed(finalSize, QImage::Format_ARGB32_Premultiplied);
                reconstructed.fill(Qt::transparent);
                QPainter p(&reconstructed);
                const int drawX = (finalSize.width() - sub.width()) / 2 + sf.offset.x();
                const int drawY = (finalSize.height() - sub.height()) / 2 - sf.offset.y();
                p.drawImage(drawX, drawY, sub);
                p.end();

                imageCache_.emplace(cacheKey, reconstructed);
                return reconstructed;
            }
        }
    }

    imageCache_.emplace(cacheKey, QImage{});
    return {};
}

QImage AssetCache::getTintedImage(const csdstudio::core::ResourceSpec& res, csdstudio::core::ColorRGBA rgb) {
    QImage base = getSpriteImage(res);
    if (base.isNull() || (rgb.r == 255 && rgb.g == 255 && rgb.b == 255)) {
        return base;
    }
    const std::string key = res.plist + "|" + res.path + "#" +
                            std::to_string(rgb.r) + "," +
                            std::to_string(rgb.g) + "," +
                            std::to_string(rgb.b);
    auto it = tintedCache_.find(key);
    if (it != tintedCache_.end()) {
        return it->second;
    }
    if (tintedCache_.size() > 512) {
        tintedCache_.clear();
    }

    QImage tinted = base.convertToFormat(QImage::Format_ARGB32);
    const int h = tinted.height();
    const int w = tinted.width();
    for (int y = 0; y < h; ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(tinted.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb px = line[x];
            const int a = qAlpha(px);
            if (a == 0) continue;
            const int r = (qRed(px) * rgb.r + 127) / 255;
            const int g = (qGreen(px) * rgb.g + 127) / 255;
            const int b = (qBlue(px) * rgb.b + 127) / 255;
            line[x] = qRgba(r, g, b, a);
        }
    }
    tinted = tinted.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    tintedCache_.emplace(key, tinted);
    return tinted;
}

const AssetCache::ParsedPlist* AssetCache::loadPlist(const std::string& plistRelPath) {
    auto existing = plistCache_.find(plistRelPath);
    if (existing != plistCache_.end()) {
        return &existing->second;
    }

    ParsedPlist parsed;
    auto plistFile = paths_.resolveAsset(plistRelPath);
    if (plistFile.empty()) {
        auto [ins, _] = plistCache_.emplace(plistRelPath, std::move(parsed));
        return &ins->second;
    }

    QFile file(QString::fromStdString(plistFile.string()));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        auto [ins, _] = plistCache_.emplace(plistRelPath, std::move(parsed));
        return &ins->second;
    }

    QXmlStreamReader xml(&file);
    QString textureFileName;
    int dictDepth = 0;
    QString topSection;
    QString currentFrameName;
    PlistSubFrame currentFrame;
    QString currentPropKey;

    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QString tag = xml.name().toString();
            if (tag == QLatin1String("dict")) {
                ++dictDepth;
                if (dictDepth == 3 && topSection == QLatin1String("frames")) {
                    currentFrame = PlistSubFrame{};
                }
            } else if (tag == QLatin1String("key")) {
                const QString k = xml.readElementText();
                if (dictDepth == 1) {
                    topSection = k;
                } else if (dictDepth == 2 && topSection == QLatin1String("frames")) {
                    currentFrameName = k;
                } else if (dictDepth == 2 && topSection == QLatin1String("metadata")) {
                    currentPropKey = k;
                } else if (dictDepth == 3 && topSection == QLatin1String("frames")) {
                    currentPropKey = k;
                }
            } else if (dictDepth == 2 && topSection == QLatin1String("metadata") && tag == QLatin1String("string")) {
                const QString val = xml.readElementText();
                if (currentPropKey == QLatin1String("realTextureFileName") ||
                    (currentPropKey == QLatin1String("textureFileName") && textureFileName.isEmpty())) {
                    textureFileName = val;
                }
            } else if (dictDepth == 3 && topSection == QLatin1String("frames")) {
                if (tag == QLatin1String("string")) {
                    const QString val = xml.readElementText();
                    if (currentPropKey == QLatin1String("frame") || currentPropKey == QLatin1String("textureRect")) {
                        auto v = parseBraceInts(val);
                        if (v.size() >= 4) currentFrame.rect = QRect(v[0], v[1], v[2], v[3]);
                    } else if (currentPropKey == QLatin1String("offset") || currentPropKey == QLatin1String("spriteOffset")) {
                        auto v = parseBraceInts(val);
                        if (v.size() >= 2) currentFrame.offset = QPoint(v[0], v[1]);
                    } else if (currentPropKey == QLatin1String("sourceSize") || currentPropKey == QLatin1String("spriteSourceSize")) {
                        auto v = parseBraceInts(val);
                        if (v.size() >= 2) currentFrame.sourceSize = QSize(v[0], v[1]);
                    }
                } else if (tag == QLatin1String("true")) {
                    if (currentPropKey == QLatin1String("rotated") || currentPropKey == QLatin1String("textureRotated")) {
                        currentFrame.rotated = true;
                    }
                } else if (tag == QLatin1String("false")) {
                    if (currentPropKey == QLatin1String("rotated") || currentPropKey == QLatin1String("textureRotated")) {
                        currentFrame.rotated = false;
                    }
                }
            }
        } else if (xml.isEndElement()) {
            if (xml.name() == QLatin1String("dict")) {
                if (dictDepth == 3 && topSection == QLatin1String("frames") && !currentFrameName.isEmpty()) {
                    parsed.frames[normalizeFrameKey(currentFrameName.toStdString())] = currentFrame;
                }
                --dictDepth;
            }
        }
    }

    std::filesystem::path atlasPng = plistFile.parent_path() /
        (textureFileName.isEmpty() ? plistFile.stem().string() + ".png" : textureFileName.toStdString());
    if (std::filesystem::exists(atlasPng)) {
        parsed.atlasImage = QImage(QString::fromStdString(atlasPng.string()));
    }

    auto [ins, _] = plistCache_.emplace(plistRelPath, std::move(parsed));
    return &ins->second;
}

QFont AssetCache::getFont(const csdstudio::core::ResourceSpec& fontRes,
                          const std::string& fontName,
                          int pixelSize) {
    QString family;
    const std::string fontPath = !fontRes.path.empty() ? fontRes.path : fontName;
    if (!fontPath.empty()) {
        auto it = fontFamilyCache_.find(fontPath);
        if (it != fontFamilyCache_.end()) {
            family = it->second;
        } else {
            auto resolved = paths_.resolveAsset(fontPath);
            if (!resolved.empty()) {
                int id = QFontDatabase::addApplicationFont(QString::fromStdString(resolved.string()));
                if (id >= 0) {
                    const QStringList families = QFontDatabase::applicationFontFamilies(id);
                    if (!families.isEmpty()) {
                        family = families.first();
                    }
                }
            }
            if (family.isEmpty() && fontPath.find('.') == std::string::npos) {
                family = QString::fromStdString(fontPath);
            }
            fontFamilyCache_.emplace(fontPath, family);
        }
    }

    QFont font = family.isEmpty() ? QFont(QStringLiteral("PingFang SC")) : QFont(family);
    font.setPixelSize(std::max(1, pixelSize));
    return font;
}

const BmFontAtlas* AssetCache::getBmFont(const csdstudio::core::ResourceSpec& fntRes) {
    if (fntRes.path.empty()) return nullptr;
    auto existing = bmFontCache_.find(fntRes.path);
    if (existing != bmFontCache_.end()) {
        return existing->second.get();
    }

    auto resolved = paths_.resolveAsset(fntRes.path);
    if (resolved.empty()) {
        bmFontCache_.emplace(fntRes.path, nullptr);
        return nullptr;
    }

    QFile file(QString::fromStdString(resolved.string()));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        bmFontCache_.emplace(fntRes.path, nullptr);
        return nullptr;
    }

    auto atlas = std::make_unique<BmFontAtlas>();
    QString pageFileName;
    QTextStream in(&file);

    auto readIntField = [](const QString& line, const QString& key, int defVal = 0) -> int {
        QRegularExpression re(key + QStringLiteral("=(-?\\d+)"));
        auto m = re.match(line);
        return m.hasMatch() ? m.captured(1).toInt() : defVal;
    };

    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.startsWith(QLatin1String("common "))) {
            atlas->lineHeight = readIntField(line, QStringLiteral("lineHeight"), 32);
        } else if (line.startsWith(QLatin1String("page "))) {
            static const QRegularExpression fileRe(QStringLiteral("file=\"([^\"]+)\""));
            auto m = fileRe.match(line);
            if (m.hasMatch()) pageFileName = m.captured(1);
        } else if (line.startsWith(QLatin1String("char "))) {
            BmFontGlyph g;
            g.id = readIntField(line, QStringLiteral("id"), -1);
            g.x = readIntField(line, QStringLiteral("x"));
            g.y = readIntField(line, QStringLiteral("y"));
            g.width = readIntField(line, QStringLiteral("width"));
            g.height = readIntField(line, QStringLiteral("height"));
            g.xoffset = readIntField(line, QStringLiteral("xoffset"));
            g.yoffset = readIntField(line, QStringLiteral("yoffset"));
            g.xadvance = readIntField(line, QStringLiteral("xadvance"));
            if (g.id >= 0) {
                atlas->glyphs[static_cast<uint32_t>(g.id)] = g;
            }
        }
    }

    if (!pageFileName.isEmpty()) {
        auto pngPath = resolved.parent_path() / pageFileName.toStdString();
        if (std::filesystem::exists(pngPath)) {
            atlas->pageImage = QImage(QString::fromStdString(pngPath.string()))
                                   .convertToFormat(QImage::Format_ARGB32_Premultiplied);
        }
    }

    const BmFontAtlas* ptr = atlas.get();
    bmFontCache_.emplace(fntRes.path, std::move(atlas));
    return ptr;
}

const csdstudio::core::CsdEditorSession* AssetCache::getProjectNodeCsd(const std::string& relativeCsdPath) {
    if (relativeCsdPath.empty()) return nullptr;
    auto it = subCsdCache_.find(relativeCsdPath);
    if (it != subCsdCache_.end()) {
        return it->second.get();
    }

    auto resolved = paths_.resolveAsset(relativeCsdPath);
    if (resolved.empty()) {
        subCsdCache_.emplace(relativeCsdPath, nullptr);
        return nullptr;
    }

    auto session = std::make_unique<csdstudio::core::CsdEditorSession>();
    if (!session->loadFromFile(resolved.string())) {
        subCsdCache_.emplace(relativeCsdPath, nullptr);
        return nullptr;
    }

    const auto* ptr = session.get();
    subCsdCache_.emplace(relativeCsdPath, std::move(session));
    return ptr;
}

} // namespace csdstudio::renderer
