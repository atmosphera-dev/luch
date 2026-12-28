#pragma once

#include <QString>
#include <QStringView>

#include <optional>

namespace Luch {

// The switch in the command that Windows runs for a link. Everything behind it
// and one space is the link, with all its quotes and spaces.
inline constexpr QStringView kSingleArgument = u"--single-argument";

// The link in a whole command line as Windows has it, if it is one for a link.
// The switch only counts directly behind the program.
std::optional<QString> singleArgument(QStringView commandLine);

// Undoes attachConsole(): closing the console ends every program that is
// connected to it. What is written later goes nowhere.
void leaveConsole();

} // namespace Luch
