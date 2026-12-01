#include "renderer/ParticleSystem.h"

#include <QFile>
#include <QPainter>
#include <QXmlStreamReader>
#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <utility>

namespace csdstudio::renderer {

namespace {

constexpr double kPi = 3.14159265358979323846;

double degToRad(double deg) { return deg * kPi / 180.0; }
double lerp(double a, double b, double t) { return a + (b - a) * t; }

std::vector<double> readRealArray(QXmlStreamReader& reader) {
    std::vector<double> values;
    while (!reader.atEnd()) {
        const auto token = reader.readNext();
        if (token == QXmlStreamReader::EndElement) break; // </array>
        if (token != QXmlStreamReader::StartElement) continue;
        const QString name = reader.name().toString();
        if (name == QLatin1String("real") || name == QLatin1String("integer")) {
            values.push_back(reader.readElementText().toDouble());
        } else if (name == QLatin1String("true") || name == QLatin1String("false")) {
            values.push_back(name == QLatin1String("true") ? 1.0 : 0.0);
            reader.skipCurrentElement();
        } else {
            reader.skipCurrentElement();
        }
    }
    return values;
}

QPointF pointFrom(const std::vector<double>& values) {
    if (values.empty()) return QPointF(0.0, 0.0);
    if (values.size() == 1) return QPointF(values[0], values[0]);
    return QPointF(values[0], values[1]);
}

// Cocos particle plists mix 0..255 and 0..1 colour conventions; normalise both.
QColor colorFrom(const std::vector<double>& values) {
    if (values.size() < 3) return QColor(255, 255, 255, 255);
    const double rgbMax = std::max({values[0], values[1], values[2]});
    const double rgbScale = rgbMax <= 1.0001 ? 255.0 : 1.0;
    double alphaScale = rgbScale;
    if (values.size() >= 4) {
        if (values[3] <= 1.0001 && rgbMax > 1.5) alphaScale = 255.0;
    }
    const auto channel = [](double v) {
        return int(std::clamp(std::lround(v), 0L, 255L));
    };
    const double a = values.size() >= 4 ? values[3] * alphaScale : 255.0;
    return QColor(channel(values[0] * rgbScale), channel(values[1] * rgbScale),
                  channel(values[2] * rgbScale), channel(a));
}

// Legacy Particle Designer plists store colours as separate 0..1 channel keys
// (startColorRed / finishColorAlpha / startColorVarianceBlue ...).
bool applyLegacyColorKey(const QString& key, double value, ParticleSystemDesc* out) {
    QColor* base = nullptr;
    QString channel = key;
    if (channel.startsWith(QLatin1String("startColor"))) {
        base = &out->startColor;
        channel = channel.mid(10);
    } else if (channel.startsWith(QLatin1String("finishColor"))) {
        base = &out->endColor;
        channel = channel.mid(11);
    } else {
        return false;
    }

    bool variance = false;
    if (channel.startsWith(QLatin1String("Variance"))) {
        variance = true;
        channel = channel.mid(8);
    }
    QColor* target = variance
                         ? (base == &out->startColor ? &out->startColorVar : &out->endColorVar)
                         : base;

    const int v = int(std::clamp(std::lround(value <= 1.0 ? value * 255.0 : value), 0L, 255L));
    QColor color = *target;
    if (channel == QLatin1String("Red")) color.setRed(v);
    else if (channel == QLatin1String("Green")) color.setGreen(v);
    else if (channel == QLatin1String("Blue")) color.setBlue(v);
    else if (channel == QLatin1String("Alpha")) color.setAlpha(v);
    else return false;
    *target = color;
    return true;
}

void applyKey(QXmlStreamReader& reader, const QString& key, ParticleSystemDesc* out) {
    const QString type = reader.name().toString();

    const auto asDouble = [&](double fallback) {
        if (type == QLatin1String("real") || type == QLatin1String("integer") ||
            type == QLatin1String("string")) {
            bool ok = false;
            const double v = reader.readElementText().toDouble(&ok);
            return ok ? v : fallback;
        }
        reader.skipCurrentElement();
        return fallback;
    };
    const auto asString = [&]() {
        if (type == QLatin1String("string")) return reader.readElementText();
        reader.skipCurrentElement();
        return QString();
    };
    const auto asArray = [&]() {
        if (type == QLatin1String("array")) return readRealArray(reader);
        if (type == QLatin1String("real") || type == QLatin1String("integer") ||
            type == QLatin1String("string")) {
            bool ok = false;
            const double v = reader.readElementText().toDouble(&ok);
            return std::vector<double>{ok ? v : 0.0};
        }
        reader.skipCurrentElement();
        return std::vector<double>();
    };

    if (key == QLatin1String("textureFileName")) {
        out->textureFileName = asString();
    } else if (key == QLatin1String("textureImageData")) {
        out->textureImageData = asString().toUtf8();
    } else if (key == QLatin1String("maxParticles")) {
        out->maxParticles = std::max(1, int(asDouble(out->maxParticles)));
    } else if (key == QLatin1String("angle")) {
        out->angle = asDouble(out->angle);
    } else if (key == QLatin1String("angleVar")) {
        out->angleVar = asDouble(out->angleVar);
    } else if (key == QLatin1String("duration")) {
        out->duration = asDouble(out->duration);
    } else if (key == QLatin1String("life")) {
        out->life = asDouble(out->life);
    } else if (key == QLatin1String("lifeVar")) {
        out->lifeVar = asDouble(out->lifeVar);
    } else if (key == QLatin1String("emissionRate")) {
        out->emissionRate = asDouble(out->emissionRate);
    } else if (key == QLatin1String("emitterMode")) {
        out->emitterMode = int(asDouble(out->emitterMode));
    } else if (key == QLatin1String("gravity")) {
        out->gravity = pointFrom(asArray());
    } else if (key == QLatin1String("speed")) {
        const auto values = asArray();
        out->speed = values.size() >= 2 ? QPointF(values[0], values[1])
                                        : pointFrom(values);
    } else if (key == QLatin1String("speedVar")) {
        out->speedVar = asDouble(out->speedVar);
    } else if (key == QLatin1String("tangentialAccel")) {
        out->tangentialAccel = asDouble(out->tangentialAccel);
    } else if (key == QLatin1String("tangentialAccelVar")) {
        out->tangentialAccelVar = asDouble(out->tangentialAccelVar);
    } else if (key == QLatin1String("radialAccel")) {
        out->radialAccel = asDouble(out->radialAccel);
    } else if (key == QLatin1String("radialAccelVar")) {
        out->radialAccelVar = asDouble(out->radialAccelVar);
    } else if (key == QLatin1String("position")) {
        out->sourcePosition = pointFrom(asArray());
    } else if (key == QLatin1String("positionVar")) {
        out->sourcePositionVar = pointFrom(asArray());
    } else if (key == QLatin1String("startRadius")) {
        out->startRadius = asDouble(out->startRadius);
    } else if (key == QLatin1String("startRadiusVar")) {
        out->startRadiusVar = asDouble(out->startRadiusVar);
    } else if (key == QLatin1String("endRadius")) {
        out->endRadius = asDouble(out->endRadius);
    } else if (key == QLatin1String("endRadiusVar")) {
        out->endRadiusVar = asDouble(out->endRadiusVar);
    } else if (key == QLatin1String("rotatePerS")) {
        out->rotatePerSecond = asDouble(out->rotatePerSecond);
    } else if (key == QLatin1String("rotatePerSVar")) {
        out->rotatePerSecondVar = asDouble(out->rotatePerSecondVar);
    } else if (key == QLatin1String("startSize")) {
        out->startSize = asDouble(out->startSize);
    } else if (key == QLatin1String("startSizeVar")) {
        out->startSizeVar = asDouble(out->startSizeVar);
    } else if (key == QLatin1String("endSize")) {
        out->endSize = asDouble(out->endSize);
    } else if (key == QLatin1String("endSizeVar")) {
        out->endSizeVar = asDouble(out->endSizeVar);
    } else if (key == QLatin1String("startSpin")) {
        out->startSpin = asDouble(out->startSpin);
    } else if (key == QLatin1String("startSpinVar")) {
        out->startSpinVar = asDouble(out->startSpinVar);
    } else if (key == QLatin1String("endSpin")) {
        out->endSpin = asDouble(out->endSpin);
    } else if (key == QLatin1String("endSpinVar")) {
        out->endSpinVar = asDouble(out->endSpinVar);
    } else if (key == QLatin1String("startColor")) {
        out->startColor = colorFrom(asArray());
    } else if (key == QLatin1String("startColorVar")) {
        out->startColorVar = colorFrom(asArray());
    } else if (key == QLatin1String("endColor")) {
        out->endColor = colorFrom(asArray());
    } else if (key == QLatin1String("endColorVar")) {
        out->endColorVar = colorFrom(asArray());
    } else if (key == QLatin1String("blendFuncSource")) {
        out->blendSrc = int(asDouble(out->blendSrc));
    } else if (key == QLatin1String("blendFuncDestination")) {
        out->blendDst = int(asDouble(out->blendDst));
    }
    // --- Legacy Particle Designer key names (same semantics) ------------------
    else if (key == QLatin1String("angleVariance")) {
        out->angleVar = asDouble(out->angleVar);
    } else if (key == QLatin1String("emitterType")) {
        out->emitterMode = int(asDouble(out->emitterMode));
    } else if (key == QLatin1String("particleLifespan")) {
        out->life = asDouble(out->life);
    } else if (key == QLatin1String("particleLifespanVariance")) {
        out->lifeVar = asDouble(out->lifeVar);
    } else if (key == QLatin1String("gravityx")) {
        out->gravity.setX(asDouble(out->gravity.x()));
    } else if (key == QLatin1String("gravityy")) {
        out->gravity.setY(asDouble(out->gravity.y()));
    } else if (key == QLatin1String("speedVariance")) {
        out->speedVar = asDouble(out->speedVar);
    } else if (key == QLatin1String("radialAcceleration")) {
        out->radialAccel = asDouble(out->radialAccel);
    } else if (key == QLatin1String("radialAccelVariance")) {
        out->radialAccelVar = asDouble(out->radialAccelVar);
    } else if (key == QLatin1String("tangentialAcceleration")) {
        out->tangentialAccel = asDouble(out->tangentialAccel);
    } else if (key == QLatin1String("tangentialAccelVariance")) {
        out->tangentialAccelVar = asDouble(out->tangentialAccelVar);
    } else if (key == QLatin1String("startParticleSize")) {
        out->startSize = asDouble(out->startSize);
    } else if (key == QLatin1String("startParticleSizeVariance")) {
        out->startSizeVar = asDouble(out->startSizeVar);
    } else if (key == QLatin1String("finishParticleSize")) {
        out->endSize = asDouble(out->endSize);
    } else if (key == QLatin1String("finishParticleSizeVariance")) {
        out->endSizeVar = asDouble(out->endSizeVar);
    } else if (key == QLatin1String("rotationStart")) {
        out->startSpin = asDouble(out->startSpin);
    } else if (key == QLatin1String("rotationStartVariance")) {
        out->startSpinVar = asDouble(out->startSpinVar);
    } else if (key == QLatin1String("rotationEnd")) {
        out->endSpin = asDouble(out->endSpin);
    } else if (key == QLatin1String("rotationEndVariance")) {
        out->endSpinVar = asDouble(out->endSpinVar);
    } else if (key == QLatin1String("sourcePositionx")) {
        out->sourcePosition.setX(asDouble(out->sourcePosition.x()));
    } else if (key == QLatin1String("sourcePositiony")) {
        out->sourcePosition.setY(asDouble(out->sourcePosition.y()));
    } else if (key == QLatin1String("sourcePositionVariancex")) {
        out->sourcePositionVar.setX(asDouble(out->sourcePositionVar.x()));
    } else if (key == QLatin1String("sourcePositionVariancey")) {
        out->sourcePositionVar.setY(asDouble(out->sourcePositionVar.y()));
    } else if (key == QLatin1String("maxRadius")) {
        out->startRadius = asDouble(out->startRadius);
    } else if (key == QLatin1String("maxRadiusVariance")) {
        out->startRadiusVar = asDouble(out->startRadiusVar);
    } else if (key == QLatin1String("minRadius")) {
        out->endRadius = asDouble(out->endRadius);
    } else if (key == QLatin1String("minRadiusVariance")) {
        out->endRadiusVar = asDouble(out->endRadiusVar);
    } else if (key == QLatin1String("rotatePerSecondVariance")) {
        out->rotatePerSecondVar = asDouble(out->rotatePerSecondVar);
    } else if (key.startsWith(QLatin1String("startColor")) ||
               key.startsWith(QLatin1String("finishColor"))) {
        applyLegacyColorKey(key, asDouble(0.0), out);
    } else {
        asDouble(0.0); // consume unknown scalars / skip arrays & dicts
    }
}

} // namespace

QImage decodeParticleTextureData(const QByteArray& encoded) {
    if (encoded.isEmpty()) return QImage();
    const QByteArray raw = QByteArray::fromBase64(encoded);
    if (raw.isEmpty()) return QImage();

    // gzip magic (Cocos Studio's exporter gzips the PNG before base64).
    if (raw.size() > 2 && static_cast<uchar>(raw[0]) == 0x1f &&
        static_cast<uchar>(raw[1]) == 0x8b) {
        z_stream stream{};
        if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK) return QImage();
        stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(raw.constData()));
        stream.avail_in = static_cast<uInt>(raw.size());

        QByteArray inflated;
        char buffer[64 * 1024];
        int status = Z_OK;
        while (status == Z_OK) {
            stream.next_out = reinterpret_cast<Bytef*>(buffer);
            stream.avail_out = sizeof(buffer);
            status = inflate(&stream, Z_NO_FLUSH);
            if (status != Z_OK && status != Z_STREAM_END) {
                inflateEnd(&stream);
                return QImage();
            }
            inflated.append(buffer, static_cast<int>(sizeof(buffer) - stream.avail_out));
        }
        inflateEnd(&stream);
        return QImage::fromData(inflated);
    }

    return QImage::fromData(raw);
}

bool loadParticlePlist(const QString& absolutePath, ParticleSystemDesc* out) {    *out = ParticleSystemDesc{};
    if (absolutePath.isEmpty()) return false;

    QFile file(absolutePath);
    if (!file.open(QIODevice::ReadOnly)) return false;

    QXmlStreamReader reader(&file);

    // Advance to the top-level <dict> inside <plist>.
    bool inDict = false;
    while (!reader.atEnd()) {
        if (reader.readNext() == QXmlStreamReader::StartElement &&
            reader.name() == QLatin1String("dict")) {
            inDict = true;
            break;
        }
    }
    if (!inDict) return false;

    while (!reader.atEnd()) {
        const auto token = reader.readNext();
        if (token == QXmlStreamReader::EndElement && reader.name() == QLatin1String("dict")) break;
        if (token != QXmlStreamReader::StartElement || reader.name() != QLatin1String("key")) continue;

        const QString key = reader.readElementText();
        // Skip whitespace/character tokens until the value element starts.
        while (!reader.atEnd() && reader.readNext() != QXmlStreamReader::StartElement) {
        }
        if (reader.atEnd()) break;
        applyKey(reader, key, out);
    }

    if (reader.hasError()) return false;
    out->loaded = true;
    return true;
}

ParticleSnapshot renderParticleSnapshot(const ParticleSystemDesc& desc, const QImage& texture) {
    ParticleSnapshot out;
    if (texture.isNull() || !desc.loaded) return out;

    struct Particle {
        double x = 0.0;
        double y = 0.0;
        double size = 1.0;
        double rotation = 0.0;
        QColor color;
    };

    const int count = std::clamp(desc.maxParticles > 0 ? desc.maxParticles : 100, 1, 400);
    uint32_t seed = 0x9e3779b9u;
    const auto rnd = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return double((seed >> 8) & 0xffffffu) / double(0xffffffu);
    };
    const auto sym = [&rnd]() { return rnd() * 2.0 - 1.0; };

    const double baseSpeed = desc.speed.x() != 0.0 ? desc.speed.x() : desc.speed.y();
    double maxReach = 0.0;

    std::vector<Particle> particles;
    particles.reserve(static_cast<size_t>(count));

    for (int i = 0; i < count; ++i) {
        const double life = std::max(0.01, desc.life + sym() * desc.lifeVar);
        // Snapshot particles shortly after emission: keeps the preview framed around
        // the emitter instead of scattering tiny dots over the whole travel path.
        const double age = rnd() * life * 0.45;
        const double t = age / life;

        const double angle = degToRad(desc.angle + sym() * desc.angleVar);
        Particle particle;
        particle.x = desc.sourcePosition.x() + sym() * desc.sourcePositionVar.x();
        particle.y = desc.sourcePosition.y() + sym() * desc.sourcePositionVar.y();

        if (desc.emitterMode == 1 && (desc.startRadius > 0.0 || desc.endRadius > 0.0)) {
            const double startRadius = std::max(0.0, desc.startRadius + sym() * desc.startRadiusVar);
            const double endRadius = desc.endRadius >= 0.0
                                        ? std::max(0.0, desc.endRadius + sym() * desc.endRadiusVar)
                                        : startRadius;
            const double radius = lerp(startRadius, endRadius, t);
            const double orbit =
                angle + degToRad(desc.rotatePerSecond + sym() * desc.rotatePerSecondVar) * age;
            particle.x += std::cos(orbit) * radius;
            particle.y += std::sin(orbit) * radius;
        } else {
            const double speed = std::max(0.0, baseSpeed + sym() * desc.speedVar);
            particle.x += std::cos(angle) * speed * age + 0.5 * desc.gravity.x() * age * age;
            particle.y += std::sin(angle) * speed * age + 0.5 * desc.gravity.y() * age * age;
        }

        double size = desc.startSize + sym() * desc.startSizeVar;
        const double endSize = desc.endSize >= 0.0 ? desc.endSize + sym() * desc.endSizeVar : size;
        size = std::max(0.5, lerp(size, endSize, t));

        const auto channel = [&](int from, int fromVar, int to, int toVar) {
            const double a = from + sym() * fromVar;
            const double b = to + sym() * toVar;
            return int(std::clamp(std::lround(lerp(a, b, t)), 0L, 255L));
        };
        particle.color = QColor(channel(desc.startColor.red(), desc.startColorVar.red(),
                                        desc.endColor.red(), desc.endColorVar.red()),
                                channel(desc.startColor.green(), desc.startColorVar.green(),
                                        desc.endColor.green(), desc.endColorVar.green()),
                                channel(desc.startColor.blue(), desc.startColorVar.blue(),
                                        desc.endColor.blue(), desc.endColorVar.blue()),
                                channel(desc.startColor.alpha(), desc.startColorVar.alpha(),
                                        desc.endColor.alpha(), desc.endColorVar.alpha()));
        particle.rotation = lerp(desc.startSpin + sym() * desc.startSpinVar,
                                 desc.endSpin + sym() * desc.endSpinVar, t);
        particle.size = size;

        maxReach = std::max(maxReach, std::hypot(particle.x, particle.y) + size * 0.5);
        particles.push_back(particle);
    }

    const double worldSide = std::max(32.0, maxReach * 2.0);
    const double pixelsPerUnit = std::min(1.0, 1024.0 / worldSide);
    const int side = std::max(16, int(std::ceil(worldSide * pixelsPerUnit)));

    out.image = QImage(side, side, QImage::Format_ARGB32_Premultiplied);
    if (out.image.isNull()) return ParticleSnapshot{};
    out.image.fill(Qt::transparent);
    out.worldSize = QSizeF(worldSide, worldSide);

    QPainter painter(&out.image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const double center = side / 2.0;

    // Quantised tint cache: a few hundred particles share a handful of bitmaps.
    std::unordered_map<uint32_t, QImage> tintCache;
    const auto tintedTexture = [&](const QColor& color) -> const QImage& {
        const uint32_t key = (uint32_t(color.red() >> 3) << 10) |
                             (uint32_t(color.green() >> 3) << 5) | uint32_t(color.blue() >> 3);
        auto it = tintCache.find(key);
        if (it != tintCache.end()) return it->second;
        QImage tinted = texture.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QPainter tintPainter(&tinted);
        tintPainter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tintPainter.fillRect(tinted.rect(), QColor(color.red(), color.green(), color.blue()));
        tintPainter.end();
        return tintCache.emplace(key, std::move(tinted)).first->second;
    };

    const double texAspect =
        double(texture.height()) / std::max(1, texture.width());
    for (const Particle& particle : particles) {
        const double w = particle.size * pixelsPerUnit;
        if (w < 0.5) continue;
        const double h = w * texAspect;
        painter.save();
        painter.setOpacity(std::clamp(particle.color.alpha() / 255.0, 0.0, 1.0));
        painter.translate(center + particle.x * pixelsPerUnit,
                          center - particle.y * pixelsPerUnit);
        painter.rotate(-particle.rotation);
        painter.drawImage(QRectF(-w * 0.5, -h * 0.5, w, h), tintedTexture(particle.color));
        painter.restore();
    }
    painter.end();
    return out;
}

void renderParticleFrame(QPainter& painter,
                         const ParticleSystemDesc& desc,
                         const QImage& texture,
                         double timeSeconds) {
    if (texture.isNull() || !desc.loaded) return;

    const int count = std::clamp(desc.maxParticles > 0 ? desc.maxParticles : 100, 1, 260);
    const double baseLife = std::max(0.05, desc.life);
    const double baseSpeed = desc.speed.x() != 0.0 ? desc.speed.x() : desc.speed.y();
    const double texAspect = double(texture.height()) / std::max(1, texture.width());
    const bool hasRadialOrTangential =
        std::abs(desc.radialAccel) > 1e-3 || std::abs(desc.radialAccelVar) > 1e-3 ||
        std::abs(desc.tangentialAccel) > 1e-3 || std::abs(desc.tangentialAccelVar) > 1e-3;

    // Quantised RGB tint cache shared across particles in this draw pass.
    std::unordered_map<uint32_t, QImage> tintCache;
    const auto tintedTexture = [&](const QColor& color) -> const QImage& {
        const uint32_t key = (uint32_t(color.red() >> 3) << 10) |
                             (uint32_t(color.green() >> 3) << 5) | uint32_t(color.blue() >> 3);
        auto it = tintCache.find(key);
        if (it != tintCache.end()) return it->second;
        QImage tinted = texture.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QPainter tintPainter(&tinted);
        tintPainter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tintPainter.fillRect(tinted.rect(), QColor(color.red(), color.green(), color.blue()));
        tintPainter.end();
        return tintCache.emplace(key, std::move(tinted)).first->second;
    };

    const auto hashSeed = [](uint32_t a, uint32_t b) {
        uint32_t h = a * 0x9e3779b1u ^ (b * 0x85ebca6bu + 0x27d4eb2du);
        h ^= h >> 15;
        h *= 0x2c1b3c6du;
        h ^= h >> 12;
        return h;
    };

    const double tNow = std::max(0.0, timeSeconds);
    for (int i = 0; i < count; ++i) {
        // Stable per-slot phase so particles emit continuously rather than in a single pulse.
        uint32_t slotSeed = hashSeed(static_cast<uint32_t>(i + 1), 0x517cc1b7u);
        const auto slotRnd = [&slotSeed]() {
            slotSeed = slotSeed * 1664525u + 1013904223u;
            return double((slotSeed >> 8) & 0xffffffu) / double(0xffffffu);
        };
        const double phase = (static_cast<double>(i) + slotRnd() * 0.85) / static_cast<double>(count);
        const double slotPeriod = std::max(0.05, baseLife * (0.85 + slotRnd() * 0.30));
        const double shifted = tNow + phase * slotPeriod;
        const uint32_t cycle = static_cast<uint32_t>(std::floor(shifted / slotPeriod));
        const double age = shifted - static_cast<double>(cycle) * slotPeriod;

        uint32_t seed = hashSeed(static_cast<uint32_t>(i + 1), cycle + 1u);
        const auto rnd = [&seed]() {
            seed = seed * 1664525u + 1013904223u;
            return double((seed >> 8) & 0xffffffu) / double(0xffffffu);
        };
        const auto sym = [&rnd]() { return rnd() * 2.0 - 1.0; };

        const double life = std::max(0.05, baseLife + sym() * desc.lifeVar);
        if (age >= life) continue;
        const double t = std::clamp(age / life, 0.0, 1.0);

        const double angle = degToRad(desc.angle + sym() * desc.angleVar);
        double px = desc.sourcePosition.x() + sym() * desc.sourcePositionVar.x();
        double py = desc.sourcePosition.y() + sym() * desc.sourcePositionVar.y();

        if (desc.emitterMode == 1) {
            const double startRadius = std::max(0.0, desc.startRadius + sym() * desc.startRadiusVar);
            const double endRadius = desc.endRadius >= 0.0
                                         ? std::max(0.0, desc.endRadius + sym() * desc.endRadiusVar)
                                         : startRadius;
            const double radius = lerp(startRadius, endRadius, t);
            const double orbit =
                angle + degToRad(desc.rotatePerSecond + sym() * desc.rotatePerSecondVar) * age;
            px += std::cos(orbit) * radius;
            py += std::sin(orbit) * radius;
        } else {
            const double speed = std::max(0.0, baseSpeed + sym() * desc.speedVar);
            double vx = std::cos(angle) * speed;
            double vy = std::sin(angle) * speed;
            if (!hasRadialOrTangential) {
                px += vx * age + 0.5 * desc.gravity.x() * age * age;
                py += vy * age + 0.5 * desc.gravity.y() * age * age;
            } else {
                const double radAcc = desc.radialAccel + sym() * desc.radialAccelVar;
                const double tanAcc = desc.tangentialAccel + sym() * desc.tangentialAccelVar;
                constexpr int kSteps = 8;
                const double dt = age / kSteps;
                for (int s = 0; s < kSteps; ++s) {
                    double rx = 0.0;
                    double ry = 0.0;
                    const double dist = std::hypot(px, py);
                    if (dist > 1e-4) {
                        rx = px / dist;
                        ry = py / dist;
                    }
                    const double tx = -ry;
                    const double ty = rx;
                    const double ax = desc.gravity.x() + rx * radAcc + tx * tanAcc;
                    const double ay = desc.gravity.y() + ry * radAcc + ty * tanAcc;
                    vx += ax * dt;
                    vy += ay * dt;
                    px += vx * dt;
                    py += vy * dt;
                }
            }
        }

        const double startSz = desc.startSize + sym() * desc.startSizeVar;
        const double endSz = desc.endSize >= 0.0 ? desc.endSize + sym() * desc.endSizeVar : startSz;
        const double w = std::max(0.5, lerp(startSz, endSz, t));
        const double h = w * texAspect;

        const auto channel = [&](int from, int fromVar, int to, int toVar) {
            const double a = from + sym() * fromVar;
            const double b = to + sym() * toVar;
            return int(std::clamp(std::lround(lerp(a, b, t)), 0L, 255L));
        };
        const QColor color(channel(desc.startColor.red(), desc.startColorVar.red(),
                                   desc.endColor.red(), desc.endColorVar.red()),
                           channel(desc.startColor.green(), desc.startColorVar.green(),
                                   desc.endColor.green(), desc.endColorVar.green()),
                           channel(desc.startColor.blue(), desc.startColorVar.blue(),
                                   desc.endColor.blue(), desc.endColorVar.blue()),
                           channel(desc.startColor.alpha(), desc.startColorVar.alpha(),
                                   desc.endColor.alpha(), desc.endColorVar.alpha()));
        const double alpha = std::clamp(color.alpha() / 255.0, 0.0, 1.0);
        if (alpha <= 0.005) continue;

        const double rotation = lerp(desc.startSpin + sym() * desc.startSpinVar,
                                     desc.endSpin + sym() * desc.endSpinVar, t);

        painter.save();
        painter.setOpacity(painter.opacity() * alpha);
        painter.translate(px, -py);
        painter.rotate(-rotation);
        painter.drawImage(QRectF(-w * 0.5, -h * 0.5, w, h), tintedTexture(color));
        painter.restore();
    }
}

} // namespace csdstudio::renderer
