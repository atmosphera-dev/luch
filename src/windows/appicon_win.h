#pragma once

#include <QByteArrayView>
#include <QImage>
#include <QList>
#include <QString>

namespace Luch {

// An icon as the registry names it: "C:\browser.exe,2". A negative index is the
// number of a resource.
struct IconLocation {
    QString file;
    int index = 0;
};
IconLocation iconLocation(const QString &text);

// One picture of an icon, which has several for different sizes.
struct IconPicture {
    int size = 0;
    int bitsPerPixel = 0;
    // Where it is: the offset in an .ico file, or the number of a resource.
    quint32 place = 0;
    quint32 bytes = 0;
};
enum class IconSource { IcoFile, Program };
QList<IconPicture> iconPictures(QByteArrayView directory, IconSource source);
// The smallest one that is large enough, else the largest; -1 if there are none.
qsizetype bestPicture(const QList<IconPicture> &pictures, int size);

// Null if the file has no such icon. Not larger than size.
QImage loadIcon(const IconLocation &location, int size);

} // namespace Luch
