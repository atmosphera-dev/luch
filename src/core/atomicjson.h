#pragma once

#include <QJsonObject>
#include <QString>

namespace Luch {

// A stored JSON object. Failed means something is there that cannot be used,
// so callers must not treat it as absent and write over it.
struct JsonRead {
    enum State { Missing, Valid, Failed };

    State state = Missing;
    QJsonObject document;
    QString error;
};

enum class JsonCreate { Created, AlreadyExists, Failed };

JsonRead readJsonObject(const QString &path);

// Replaces path in one step; on failure the old file stays as it was.
bool writeJsonAtomically(const QString &path, const QJsonObject &document,
                         QString &error);

// Never replaces a file, even one that appears while this runs.
JsonCreate createJsonIfAbsent(const QString &path, const QJsonObject &document,
                              QString &error);

// The stored document, or defaults once they are stored. If another process
// creates the file first, its content wins.
JsonRead readOrCreateJson(const QString &path, const QJsonObject &defaults);

} // namespace Luch
