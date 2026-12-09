#pragma once

#include <QSettings>
#include <QSize>
#include <QVariantMap>

struct SuperScreen {
    bool enabled = false;
    QString mode = "host";
    int width = 1920;
    int height = 1080;
    int hz = 60;

    bool valid() const {
        return (mode == "host" || mode == "client" || mode == "custom") &&
               width > 0 && width <= 16384 && height > 0 && height <= 16384 &&
               hz > 0 && hz <= 1000;
    }

    QVariantMap values() const {
        return {{"enabled", enabled}, {"mode", mode}, {"width", width}, {"height", height}, {"hz", hz}};
    }

    static SuperScreen load(const QString& uuid) {
        QSettings settings;
        auto map = settings.value("superScreen/" + uuid).toMap();
        SuperScreen result{map.value("enabled", false).toBool(), map.value("mode", "host").toString(),
                           map.value("width", 1920).toInt(), map.value("height", 1080).toInt(),
                           map.value("hz", 60).toInt()};
        return result.valid() ? result : SuperScreen{};
    }

    QString query(QSize display) const {
        if (!enabled) return "&sunshineSuperScreen=0";
        QSize size = mode == "client" ? display : QSize(width, height);
        return QString("&sunshineSuperScreen=1&superScreenMode=%1&superScreenWidth=%2&superScreenHeight=%3&superScreenHz=%4")
                .arg(mode).arg(size.width()).arg(size.height()).arg(hz);
    }
};
