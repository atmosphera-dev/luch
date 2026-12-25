#pragma once

namespace Luch {

// What the picker does when something other than the user takes its focus.
enum class FocusLoss {
    Dismiss,
    Ignore,   // stay open without the focus: links wait, or a browser is opening
    TakeBack, // a browser came to the front while links are left
};

} // namespace Luch
