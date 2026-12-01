#include "renderer/AssetCache.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QRegularExpression>
#include <QTextStream>
#include <filesystem>

namespace csdstudio::renderer {

namespace {

// File identity used to invalidate caches when images / atlases are regenerated
// outside the editor. Mirrors the coarse timestamp resolution of some external
// volumes by folding in the file size as well.
qint64 fileStamp(const QString& path) {
    if (path.isEmpty()) return -1;
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) return -1;
    return info.lastModified().toMSecsSinceEpoch() * 1000003LL + info.size();
}

qint64 fileStamp(const std::filesystem::path& path) {
    return path.empty() ? -1 : fileStamp(QString::fromStdString(path.string()));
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
    particleCache_.clear();
    particleSnapshotCache_.clear();
    fontFamilyCache_.clear();
}

QImage AssetCache::getSpriteImage(const csdstudio::core::ResourceSpec& res) {
    if (res.path.empty() || res.type == "Default") {
        return {};
    }
    const std::string cacheKey = res.plist + "|" + res.path;
    auto cached = imageCache_.find(cacheKey);

    // 1. Try direct unpacked file first (cocosstudio/<path> or res/<path>)
    const auto directFile = paths_.resolveAsset(res.path);
    const qint64 directStamp = fileStamp(directFile);
    if (directStamp != -1) {
        if (cached != imageCache_.end() && cached->second.stamp == directStamp) {
            return cached->second.image;
        }
        QImage img(QString::fromStdString(directFile.string()));
        if (!img.isNull()) {
            img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            imageCache_[cacheKey] = CachedImage{img, directStamp};
            return img;
        }
    }

    // 2. Fallback to TexturePacker .plist sub-frame extraction
    if (!res.plist.empty()) {
        if (const ParsedPlist* plist = loadPlist(res.plist)) {
            const PlistFrame* frame =
                findPlistFrame(plist->atlas, QString::fromStdString(res.path));
            if (frame) {
                if (cached != imageCache_.end() && cached->second.stamp == plist->stamp) {
                    return cached->second.image;
                }
                const QImage reconstructed = reconstructPlistFrame(plist->atlas, *frame);
                if (!reconstructed.isNull()) {
                    imageCache_[cacheKey] = CachedImage{reconstructed, plist->stamp};
                    return reconstructed;
                }
            }
        }
    }

    imageCache_[cacheKey] = CachedImage{QImage{}, -2}; // negative sentinel: re-evaluated
    return {};
}

QImage AssetCache::getTintedImage(const csdstudio::core::ResourceSpec& res, csdstudio::core::ColorRGBA rgb) {
    QImage base = getSpriteImage(res);
    if (base.isNull() || (rgb.r == 255 && rgb.g == 255 && rgb.b == 255)) {
        return base;
    }
    // The stamp makes tinted copies follow regenerated source images / atlases.
    const std::string baseKey = res.plist + "|" + res.path;
    auto baseIt = imageCache_.find(baseKey);
    const qint64 stamp = baseIt != imageCache_.end() ? baseIt->second.stamp : -1;
    const std::string key = baseKey + "@" + std::to_string(stamp) + "#" +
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
    const auto plistFile = paths_.resolveAsset(plistRelPath);
    const qint64 plistStamp = fileStamp(plistFile);

    auto existing = plistCache_.find(plistRelPath);
    if (existing != plistCache_.end() && existing->second.stamp == plistStamp) {
        return &existing->second;
    }

    ParsedPlist parsed;
    parsed.stamp = plistStamp;
    if (!plistFile.empty()) {
        const QString plistPath = QString::fromStdString(plistFile.string());
        loadPlistAtlas(plistPath, &parsed.atlas);
        // The atlas texture is what changes when a sprite sheet is regenerated;
        // fold its stamp into the plist stamp so sub-frames refresh too.
        const QFileInfo plistInfo(plistPath);
        const QString textureName = parsed.atlas.textureFileName.isEmpty()
                                        ? plistInfo.completeBaseName() + QStringLiteral(".png")
                                        : parsed.atlas.textureFileName;
        parsed.stamp ^= fileStamp(QDir(plistInfo.absolutePath()).filePath(textureName));
    }

    auto [ins, _] = plistCache_.insert_or_assign(plistRelPath, std::move(parsed));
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

const ParticleSystemDesc* AssetCache::getParticleSystem(const std::string& plistRelPath) {
    if (plistRelPath.empty()) return nullptr;
    auto it = particleCache_.find(plistRelPath);
    if (it != particleCache_.end()) return &it->second;

    ParticleSystemDesc desc;
    const auto resolved = paths_.resolveAsset(plistRelPath);
    if (!resolved.empty()) {
        loadParticlePlist(QString::fromStdString(resolved.string()), &desc);
    }
    return &particleCache_.emplace(plistRelPath, std::move(desc)).first->second;
}

const ParticleSnapshot* AssetCache::getParticleSnapshot(const std::string& plistRelPath) {
    if (plistRelPath.empty()) return nullptr;
    auto it = particleSnapshotCache_.find(plistRelPath);
    if (it != particleSnapshotCache_.end()) return &it->second;

    ParticleSnapshot snapshot;
    const ParticleSystemDesc* desc = getParticleSystem(plistRelPath);
    if (desc && desc->loaded) {
        QImage texture;
        if (!desc->textureFileName.isEmpty()) {
            const std::string fileName = desc->textureFileName.toStdString();
            // Particle plists usually store either a res-root-relative path or a
            // bare file name sitting next to the .plist.
            auto resolved = paths_.resolveAsset(fileName);
            if (resolved.empty()) {
                const auto parentDir = std::filesystem::path(plistRelPath).parent_path();
                if (!parentDir.empty()) {
                    resolved = paths_.resolveAsset((parentDir / fileName).generic_string());
                }
            }
            if (!resolved.empty()) {
                texture = QImage(QString::fromStdString(resolved.string()))
                              .convertToFormat(QImage::Format_ARGB32_Premultiplied);
            }
        }
        if (texture.isNull() && !desc->textureImageData.isEmpty()) {
            texture = decodeParticleTextureData(desc->textureImageData)
                          .convertToFormat(QImage::Format_ARGB32_Premultiplied);
        }
        if (!texture.isNull()) {
            snapshot = renderParticleSnapshot(*desc, texture);
        }
    }
    return &particleSnapshotCache_.emplace(plistRelPath, std::move(snapshot)).first->second;
}

} // namespace csdstudio::renderer
