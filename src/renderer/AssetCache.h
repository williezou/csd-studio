#pragma once

#include <QFont>
#include <QImage>
#include <QString>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

#include "core/scene/SceneModel.h"
#include "core/workspace/WorkspacePaths.h"
#include "renderer/ParticleSystem.h"
#include "renderer/PlistAtlas.h"

namespace csdstudio::renderer {

struct BmFontGlyph {
    int id = 0;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    int xoffset = 0;
    int yoffset = 0;
    int xadvance = 0;
};

struct BmFontAtlas {
    int lineHeight = 32;
    QImage pageImage;
    std::unordered_map<uint32_t, BmFontGlyph> glyphs;
};

class AssetCache {
public:
    explicit AssetCache(const csdstudio::core::WorkspacePaths& paths);

    void setWorkspacePaths(const csdstudio::core::WorkspacePaths& paths);
    void clear();

    // Lets the editor serve the in-memory session when the referenced sub-CSD is
    // open in a tab, instead of the (possibly stale) copy on disk.
    using LiveSessionProvider =
        std::function<const csdstudio::core::CsdEditorSession*(const std::string& absolutePath)>;
    void setLiveSessionProvider(LiveSessionProvider provider);

    // Resolves a Cocos ResourceSpec (direct PNG/JPG first, then Plist subframe fallback).
    // Returns null QImage if empty or missing.
    QImage getSpriteImage(const csdstudio::core::ResourceSpec& res);

    // Returns RGB-modulated QImage (cached when color != 255,255,255).
    QImage getTintedImage(const csdstudio::core::ResourceSpec& res, csdstudio::core::ColorRGBA rgb);

    // Loads/registers a project .ttf/.otf font and returns a configured QFont.
    QFont getFont(const csdstudio::core::ResourceSpec& fontRes,
                  const std::string& fontName,
                  int pixelSize);

    // Loads and parses an AngelCode .fnt bitmap font + its page PNG.
    const BmFontAtlas* getBmFont(const csdstudio::core::ResourceSpec& fntRes);

    // Loads and caches a referenced ProjectNode .csd session (read-only).
    const csdstudio::core::CsdEditorSession* getProjectNodeCsd(const std::string& relativeCsdPath);

    // Parses a Cocos particle .plist (Emitter Node's FileData) and renders a
    // deterministic static snapshot used by the editor canvas.
    const ParticleSystemDesc* getParticleSystem(const std::string& plistRelPath);
    const ParticleSnapshot* getParticleSnapshot(const std::string& plistRelPath);

private:
    struct CachedImage {
        QImage image;
        qint64 stamp = -1; // source file mtime/size (or plist+texture stamp)
    };
    struct ParsedPlist {
        PlistAtlas atlas;
        qint64 stamp = -1; // plist + its texture file stamp
    };
    struct CachedBmFont {
        std::unique_ptr<BmFontAtlas> atlas;
        qint64 stamp = -1; // fnt + page texture stamp
        QString pagePath;
    };
    struct CachedFont {
        QString family;
        int id = -1; // QFontDatabase registration, -1 when not a file
        qint64 stamp = -1;
    };
    struct CachedSubCsd {
        std::unique_ptr<csdstudio::core::CsdEditorSession> session;
        qint64 stamp = -1;
    };
    struct CachedParticle {
        ParticleSystemDesc desc;
        qint64 stamp = -1; // plist + texture stamp
        QString texturePath;
    };
    struct CachedParticleSnapshot {
        ParticleSnapshot snapshot;
        qint64 stamp = -1;
    };

    const ParsedPlist* loadPlist(const std::string& plistRelPath);

    csdstudio::core::WorkspacePaths paths_;
    LiveSessionProvider liveSessionProvider_;
    std::unordered_map<std::string, CachedImage> imageCache_;
    std::unordered_map<std::string, QImage> tintedCache_;
    std::unordered_map<std::string, ParsedPlist> plistCache_;
    std::unordered_map<std::string, CachedFont> fontFamilyCache_;
    std::unordered_map<std::string, CachedBmFont> bmFontCache_;
    std::unordered_map<std::string, CachedSubCsd> subCsdCache_;
    std::unordered_map<std::string, CachedParticle> particleCache_;
    std::unordered_map<std::string, CachedParticleSnapshot> particleSnapshotCache_;
};

} // namespace csdstudio::renderer
