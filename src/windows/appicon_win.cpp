#include "appicon_win.h"

#include <QDir>
#include <QFile>
#include <QScopeGuard>
#include <QtEndian>

#include <qt_windows.h>

namespace Luch {

IconLocation iconLocation(const QString &text)
{
    IconLocation location{text.trimmed(), 0};
    const qsizetype comma = location.file.lastIndexOf(QLatin1Char(','));
    bool isNumber = false;
    const int index = QStringView(location.file).sliced(comma + 1).trimmed().toInt(&isNumber);
    if (comma >= 0 && isNumber)
        location = {location.file.first(comma).trimmed(), index};
    location.file.remove(QLatin1Char('"'));
    return location;
}

QList<IconPicture> iconPictures(QByteArrayView directory, IconSource source)
{
    // Both begin with three numbers, the last of them the count. Only the end of
    // an entry differs: an offset of four bytes, or a number of two.
    constexpr qsizetype header = 6;
    const qsizetype entrySize = source == IconSource::IcoFile ? 16 : 14;
    if (directory.size() < header || qFromLittleEndian<quint16>(directory.data() + 2) != 1)
        return {};
    const int count = qFromLittleEndian<quint16>(directory.data() + 4);
    if (directory.size() < header + count * entrySize)
        return {};

    QList<IconPicture> pictures;
    for (int i = 0; i < count; ++i) {
        const char *entry = directory.data() + header + i * entrySize;
        IconPicture picture;
        const int width = uchar(entry[0]);
        picture.size = width == 0 ? 256 : width;
        picture.bitsPerPixel = qFromLittleEndian<quint16>(entry + 6);
        picture.bytes = qFromLittleEndian<quint32>(entry + 8);
        picture.place = source == IconSource::IcoFile ? qFromLittleEndian<quint32>(entry + 12)
                                                      : qFromLittleEndian<quint16>(entry + 12);
        pictures << picture;
    }
    return pictures;
}

qsizetype bestPicture(const QList<IconPicture> &pictures, int size)
{
    const auto isBetter = [size](const IconPicture &a, const IconPicture &b) {
        if (a.size == b.size)
            return a.bitsPerPixel > b.bitsPerPixel;
        if (a.size >= size && b.size >= size)
            return a.size < b.size;
        return a.size > b.size;
    };
    qsizetype best = pictures.isEmpty() ? -1 : 0;
    for (qsizetype i = 1; i < pictures.size(); ++i) {
        if (isBetter(pictures.at(i), pictures.at(best)))
            best = i;
    }
    return best;
}

namespace {

QImage decodePicture(QByteArrayView data)
{
    if (data.isEmpty())
        return {};
    constexpr DWORD version = 0x00030000;
    const HICON icon = CreateIconFromResourceEx(
        reinterpret_cast<PBYTE>(const_cast<char *>(data.data())), DWORD(data.size()), TRUE,
        version, 0, 0, LR_DEFAULTCOLOR);
    if (!icon)
        return {};
    const QImage image = QImage::fromHICON(icon);
    DestroyIcon(icon);
    return image;
}

QImage loadIcoFile(const QString &path, int size)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray data = file.readAll();
    const QList<IconPicture> pictures = iconPictures(data, IconSource::IcoFile);
    const qsizetype best = bestPicture(pictures, size);
    if (best < 0)
        return {};
    const IconPicture &picture = pictures.at(best);
    if (qint64(picture.place) + picture.bytes > data.size())
        return {};
    return decodePicture(QByteArrayView(data).sliced(picture.place, picture.bytes));
}

QByteArrayView resourceData(HMODULE program, HRSRC entry)
{
    const HGLOBAL loaded = entry ? LoadResource(program, entry) : nullptr;
    const auto *data = loaded ? static_cast<const char *>(LockResource(loaded)) : nullptr;
    return data ? QByteArrayView(data, qsizetype(SizeofResource(program, entry)))
                : QByteArrayView();
}

struct IconSearch {
    int left = 0;
    HRSRC found = nullptr;
};

BOOL CALLBACK countIcon(HMODULE program, LPCWSTR type, LPWSTR name, LONG_PTR parameter)
{
    auto *search = reinterpret_cast<IconSearch *>(parameter);
    if (search->left-- > 0)
        return TRUE;
    search->found = FindResourceW(program, name, type);
    return FALSE;
}

HRSRC findIcon(HMODULE program, int index)
{
    if (index < 0) {
        const qint64 number = -qint64(index);
        return number <= 0xffff
            ? FindResourceW(program, MAKEINTRESOURCEW(WORD(number)), RT_GROUP_ICON)
            : nullptr;
    }
    IconSearch search{index};
    EnumResourceNamesW(program, RT_GROUP_ICON, countIcon, reinterpret_cast<LONG_PTR>(&search));
    return search.found;
}

QImage loadProgramIcon(const IconLocation &location, int size)
{
    // Nothing of the program runs.
    const HMODULE program =
        LoadLibraryExW(location.file.toStdWString().c_str(), nullptr,
                       LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!program)
        return {};
    const auto release = qScopeGuard([program] { FreeLibrary(program); });
    const QList<IconPicture> pictures = iconPictures(
        resourceData(program, findIcon(program, location.index)), IconSource::Program);
    const qsizetype best = bestPicture(pictures, size);
    if (best < 0)
        return {};
    return decodePicture(resourceData(
        program, FindResourceW(program, MAKEINTRESOURCEW(pictures.at(best).place), RT_ICON)));
}

} // namespace

QImage loadIcon(const IconLocation &location, int size)
{
    // LoadLibraryExW() would look for a mere name in other folders.
    if (!QDir::isAbsolutePath(location.file))
        return {};
    const QImage image = location.file.endsWith(QStringLiteral(".ico"), Qt::CaseInsensitive)
        ? loadIcoFile(location.file, size)
        : loadProgramIcon(location, size);
    if (image.width() <= size && image.height() <= size)
        return image;
    return image.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

} // namespace Luch
