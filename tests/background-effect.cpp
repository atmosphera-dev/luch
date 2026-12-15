#include "backgroundeffect.h"

#include <QDebug>

int main()
{
    struct {
        bool managerReady;
        bool blurCapable;
        bool hasCompositor;
        bool expected;
    } cases[] = {
        {false, false, false, false},
        {false, false, true, false},
        {false, true, false, false},
        {false, true, true, false},
        {true, false, false, false},
        {true, false, true, false},
        {true, true, false, false},
        {true, true, true, true},
    };
    for (const auto &test : cases) {
        if (BackgroundEffect::computeBlurAvailable(test.managerReady, test.blurCapable,
                                                  test.hasCompositor) != test.expected) {
            qCritical() << "Unexpected blur availability:"
                        << test.managerReady << test.blurCapable << test.hasCompositor;
            return 1;
        }
    }
    return 0;
}
