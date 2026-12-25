#pragma once

namespace Luch {

// What the picker does when something other than the user takes its focus. It
// always stays open: only the user gives its links up.
enum class FocusLoss {
    Ignore,   // stay open without the focus: links wait, or a browser is opening
    TakeBack, // a browser came to the front while links are left
};

} // namespace Luch
