#pragma once
#include <QPixmap>
#include "skin.h"

namespace skin {
// Rasterize the same vector mark as the taskbar icon, with the current rail
// color and contrast-corrected accent. Keep a single DPI-specific raster.
inline QPixmap railIcon(const char *source,qreal ratio){
    static QPixmap raster;
    static QString key;
    const auto palette=c.rail.name()+c.border.name()+c.text.name()+c.focus.name();
    if(palette!=key||raster.isNull()||ratio!=raster.devicePixelRatio()){
        QByteArray svg(source);
        // Substitute placeholders first so an arbitrary user HEX value matching
        // another original color cannot accidentally be substituted twice.
        svg.replace("#101113","@tile").replace("#424448","@edge")
           .replace("#f3f4f6","@mark").replace("#b9c1c9","@core");
        svg.replace("@tile",c.rail.name().toLatin1())
           .replace("@edge",blend(c.border,c.focus,.22).name().toLatin1())
           .replace("@mark",c.text.name().toLatin1())
           .replace("@core",c.focus.name().toLatin1());
        QPixmap original;
        if(!original.loadFromData(svg,"SVG"))return {};
        const int size=qRound(46*ratio);
        raster=original.scaled(size,size,Qt::KeepAspectRatio,Qt::SmoothTransformation);
        raster.setDevicePixelRatio(ratio);
        key=palette;
    }
    return raster;
}
}
