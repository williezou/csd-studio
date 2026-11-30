#pragma once

#include <QString>
#include <QVector>

namespace csdstudio::app {

struct CsiProperties {
    QString exportType = QStringLiteral("Png");
    QString sortAlgorithm = QStringLiteral("MaxRects");
    int picturePadding = 2;
    bool allowRotation = true;
    bool allowAnySize = false;
    bool allowTrim = false;
    int maxWidth = 1024;
    int maxHeight = 1024;
};

// Editable model for a Cocos Studio 3.10 `.csi` SpriteSheet project.
class SpriteSheetDocument {
public:
    bool loadFromFile(const QString& filePath, QString* errorOut = nullptr);
    bool saveToFile(const QString& targetPath = QString(), QString* errorOut = nullptr);

    bool isDirty() const { return dirty_; }
    void markDirty() { dirty_ = true; }

    QString filePath() const { return filePath_; }
    QString displayName() const;

    const QString& name() const { return name_; }
    void setName(const QString& name);

    const QString& id() const { return id_; }
    const QString& version() const { return version_; }

    const CsiProperties& properties() const { return properties_; }
    CsiProperties& properties() { return properties_; }

    const QVector<QString>& images() const { return images_; }
    void setImages(const QVector<QString>& images);
    void setProperties(const CsiProperties& properties);

    // Paths are stored as forward-slash relative paths (e.g. "cnpolicy/foo.png").
    bool addImage(const QString& relativePath);
    bool removeImages(const QVector<int>& rows);
    bool moveImage(int from, int to);

    QString toXml() const;

private:
    QString filePath_;
    QString name_;
    QString id_;
    QString version_ = QStringLiteral("3.10.0.0");
    CsiProperties properties_;
    QVector<QString> images_;
    bool dirty_ = false;
};

} // namespace csdstudio::app
