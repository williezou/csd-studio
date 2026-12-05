#pragma once

#include <QString>

namespace csdstudio::core {
class WorkspacePaths;
struct ResourceSpec;
}

namespace csdstudio::app {

// An image that is packed into an atlas, described the way a CSD resource
// reference stores it: `Path` is the frame key (as written into the .csi / plist)
// and `Plist` is the exported atlas plist path relative to the res root.
struct AtlasSourceMatch {
    QString plistRelative;
    QString frameKey;
};

// Resolves `imagePath` (absolute, or relative to the cocosstudio/res root) to the
// atlas that packs it. Every `.csi` sprite-sheet project under the cocosstudio root
// is searched first; when none lists the image, `preferredPlist` (the reference the
// node already uses) is checked for the frame key, so TexturePacker-only atlases keep
// working. Returns false when the image is a loose (unpacked) file.
bool findAtlasSourceMatch(const core::WorkspacePaths& paths,
                          const QString& imagePath,
                          const QString& preferredPlist,
                          AtlasSourceMatch* out);

// Builds the FileData reference for an image dragged from the resource tree (or
// Finder). When a `.csi` / existing plist packs the image it becomes a sub-image
// reference (`MarkedSubImage` with the frame key + plist); otherwise it is stored
// as a loose `Normal` path relative to the mounted roots. Returns false when the
// file is not an image inside the workspace.
bool resourceSpecForImageFile(const core::WorkspacePaths& paths,
                              const QString& absoluteImagePath,
                              const QString& preferredPlist,
                              core::ResourceSpec* out);

} // namespace csdstudio::app
