#pragma once

namespace Luch {

// What the picker does when something other than the user takes its focus.
enum class FocusLoss {
    Dismiss,
    Ignore,   // a browser is being opened, the focus is meant for it
    TakeBack, // a browser came to the front while links are left
};

} // namespace Luch
