#include "backdrop.h"
#include "platform.h"

namespace Luch {

namespace {

// Nothing behind the picker is blurred, so the UI draws its solid version.
class SolidBackdrop final : public Backdrop
{
public:
    bool blurAvailable() const override { return false; }
    void setWindow(QWindow *) override {}
    void setBlurRects(const QVariantList &) override {}
};

} // namespace

std::unique_ptr<Backdrop> Platform::createBackdrop()
{
    return std::make_unique<SolidBackdrop>();
}

} // namespace Luch
