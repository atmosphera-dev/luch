#pragma once

#include <QBuffer>
#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QList>
#include <QString>
#include <QtEndian>

#include <qt_windows.h>

// Icons with pictures of one color each, so that a test sees which one it got.
struct MadePicture {
    int size;
    QColor color;
};

// Transparent, with a square of the color in the middle.
inline QByteArray madePng(const MadePicture &picture)
{
    QImage image(picture.size, picture.size, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    const int edge = picture.size / 4;
    for (int y = edge; y < picture.size - edge; ++y) {
        for (int x = edge; x < picture.size - edge; ++x)
            image.setPixelColor(x, y, picture.color);
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    return image.save(&buffer, "PNG") ? bytes : QByteArray();
}

template<typename Number>
void appendNumber(QByteArray &bytes, Number number)
{
    number = qToLittleEndian(number);
    bytes.append(reinterpret_cast<const char *>(&number), sizeof number);
}

// The directory of an icon: of an .ico file with offsets, else with the numbers
// of resources from firstPlace on.
inline QByteArray madeIconDirectory(const QList<MadePicture> &pictures, bool icoFile,
                                    quint32 firstPlace)
{
    QByteArray bytes;
    for (const int number : {0, 1, int(pictures.size())})
        appendNumber(bytes, quint16(number));
    quint32 place = firstPlace;
    for (const MadePicture &picture : pictures) {
        const auto size = quint32(madePng(picture).size());
        for (const int number : {picture.size % 256, picture.size % 256, 0, 0})
            appendNumber(bytes, quint8(number));
        appendNumber(bytes, quint16(1));
        appendNumber(bytes, quint16(32));
        appendNumber(bytes, size);
        if (icoFile)
            appendNumber(bytes, place);
        else
            appendNumber(bytes, quint16(place));
        place += icoFile ? size : 1;
    }
    return bytes;
}

inline QByteArray madeIcoFile(const QList<MadePicture> &pictures)
{
    QByteArray bytes = madeIconDirectory(pictures, true, quint32(6 + 16 * pictures.size()));
    for (const MadePicture &picture : pictures)
        bytes += madePng(picture);
    return bytes;
}

// Adds an icon with this number to an .exe file.
inline bool addIcon(const QString &program, int number, const QList<MadePicture> &pictures)
{
    const HANDLE update = BeginUpdateResourceW(program.toStdWString().c_str(), FALSE);
    if (!update)
        return false;
    const auto add = [update](int type, int id, QByteArray data) {
        return UpdateResourceW(update, MAKEINTRESOURCEW(type), MAKEINTRESOURCEW(id), 0,
                               data.data(), DWORD(data.size()));
    };
    constexpr int pictureType = 3;
    constexpr int iconType = 14;
    const int firstPlace = number * 100;
    bool added = add(iconType, number, madeIconDirectory(pictures, false, quint32(firstPlace)));
    for (int i = 0; i < pictures.size(); ++i)
        added = added && add(pictureType, firstPlace + i, madePng(pictures.at(i)));
    return EndUpdateResourceW(update, !added) && added;
}
