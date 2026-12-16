#include "backgroundeffect.h"

#include <QDebug>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QVariantMap>

Q_DECLARE_LOGGING_CATEGORY(lcBlur)

namespace {

bool checkBlurAvailability()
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
            return false;
        }
    }
    return true;
}

bool checkNormalization()
{
    const QVariantList input{
        QVariantMap{{"x", -3.2}, {"y", 5.8}, {"width", 12.2}, {"height", 7.8}},
        QVariantMap{{"width", 0}, {"height", 5}},
        QVariantMap{{"width", 7}, {"height", -2}},
        QVariantMap{{"width", 7}},
        QVariantMap{{"width", QStringLiteral("7")}, {"height", 5}},
    };
    const QList<QRect> expected{QRect(-3, 6, 12, 8), QRect(0, 0, 7, 5)};
    const QList<QRect> normalized = BackgroundEffect::normalizeBlurRects(input);
    if (normalized != expected) {
        qCritical() << "Expected normalized blur rectangles" << expected << "but got" << normalized;
        return false;
    }
    return true;
}

bool checkStagedRevisions()
{
    const QVariantMap rect{{"x", -3}, {"y", 5}, {"width", 12}, {"height", 8}};
    const QVariantMap equivalent{{"x", -3.2}, {"y", 5.2}, {"width", 12.2}, {"height", 8.2}};
    const QVariantMap moved{{"x", -2}, {"y", 5}, {"width", 12}, {"height", 8}};
    const QVariantMap invalid{{"width", 12}, {"height", 0}};
    const struct {
        QVariantList rects;
        quint64 revision;
        const char *description;
    } cases[] = {
        {{}, 1, "first empty stage"},
        {{invalid}, 1, "equivalent empty stage"},
        {{rect}, 2, "first visible stage"},
        {{rect}, 2, "identical stage"},
        {{equivalent, invalid}, 2, "equivalent integer stage"},
        {{moved}, 3, "changed stage"},
        {{rect}, 4, "return to a previous stage"},
        {{}, 5, "clear a visible stage"},
        {{}, 5, "repeat the clear"},
    };
    BackgroundEffect effect;
    bool passed = effect.stagedRevision() == 0;
    if (!passed)
        qCritical() << "Revision must be zero before the first stage";
    for (const auto &test : cases) {
        effect.setBlurRects(test.rects);
        if (effect.stagedRevision() != test.revision) {
            qCritical() << test.description << "expected revision" << test.revision
                        << "but got" << effect.stagedRevision();
            passed = false;
        }
    }
    return passed;
}

bool checkDefaultLogging()
{
    if (lcBlur().isDebugEnabled()) {
        qCritical() << "luch.blur debug logging must be disabled by default";
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    const bool availability = checkBlurAvailability();
    const bool logging = checkDefaultLogging();
    const bool normalization = checkNormalization();
    const bool staging = checkStagedRevisions();
    return availability && logging && normalization && staging ? 0 : 1;
}
