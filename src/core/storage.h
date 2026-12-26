#pragma once

#include <QString>

class QFile;

// The steps of storing a file that Qt does not offer. error says why one failed.
namespace Luch::Platform {

// Waits until the bytes written to the open file are on disk.
bool syncFile(QFile &file, QString &error);

enum class LinkResult { Created, NameTaken, Failed };
// Makes the complete file from appear as to, in one step. Never replaces an entry.
LinkResult createLink(const QString &from, const QString &to, QString &error);

enum class EntryState { Missing, Present, Unknown };
// A dangling link is an entry and not an absent file.
EntryState entryState(const QString &path, QString &error);

} // namespace Luch::Platform
