#pragma once

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <vector>

class QPainter;

namespace csdstudio::renderer {

// Subset of the Cocos2d-x / Cocos Studio particle .plist dictionary needed to
// draw a representative static preview on the canvas.
struct ParticleSystemDesc {
    bool loaded = false;

    QString textureFileName;
    QByteArray textureImageData; // base64-encoded PNG (older exporters)
    int maxParticles = 100;

    // Emitter
    double angle = 90.0;
    double angleVar = 0.0;
    double duration = -1.0;
    double life = 1.0;
    double lifeVar = 0.0;
    double emissionRate = 0.0;
    int emitterMode = 0; // 0 = gravity, 1 = radius

    // Gravity mode
    QPointF gravity{0.0, 0.0};
    QPointF speed{0.0, 0.0}; // legacy exporters store [x, y]; new ones a scalar
    double speedVar = 0.0;
    double tangentialAccel = 0.0;
    double tangentialAccelVar = 0.0;
    double radialAccel = 0.0;
    double radialAccelVar = 0.0;
    QPointF sourcePosition{0.0, 0.0};
    QPointF sourcePositionVar{0.0, 0.0};

    // Radius mode
    double startRadius = 0.0;
    double startRadiusVar = 0.0;
    double endRadius = 0.0;
    double endRadiusVar = 0.0;
    double rotatePerSecond = 0.0;
    double rotatePerSecondVar = 0.0;

    // Appearance
    double startSize = 30.0;
    double startSizeVar = 0.0;
    double endSize = -1.0; // -1 => keep startSize
    double endSizeVar = 0.0;
    double startSpin = 0.0;
    double startSpinVar = 0.0;
    double endSpin = 0.0;
    double endSpinVar = 0.0;
    QColor startColor{255, 255, 255, 255};
    QColor startColorVar{0, 0, 0, 0};
    QColor endColor{255, 255, 255, 255};
    QColor endColorVar{0, 0, 0, 0};
    int blendSrc = 1;
    int blendDst = 771;
};

// Parses an Apple-style XML .plist exported by Cocos Studio's particle editor.
bool loadParticlePlist(const QString& absolutePath, ParticleSystemDesc* out);

// Decodes the embedded textureImageData payload. Cocos Studio stores it as
// base64; some exporters gzip the PNG bytes before encoding.
QImage decodeParticleTextureData(const QByteArray& encoded);

// A deterministic "steady state" snapshot: every particle is placed somewhere in
// its own life cycle using a fixed seed, so the canvas shows the effect's shape
// and colours without animating. `worldSize` is the size the image must be drawn
// at, centered on the emitter (in particle-node local units).
struct ParticleSnapshot {
    QImage image;
    QSizeF worldSize;
};

ParticleSnapshot renderParticleSnapshot(const ParticleSystemDesc& desc,
                                        const QImage& texture);

// Renders a live animated frame at `timeSeconds` directly into `painter` in
// particle-node local coordinates (Qt Y-down: Cocos +Y is drawn toward -Y).
void renderParticleFrame(QPainter& painter,
                         const ParticleSystemDesc& desc,
                         const QImage& texture,
                         double timeSeconds);

} // namespace csdstudio::renderer
