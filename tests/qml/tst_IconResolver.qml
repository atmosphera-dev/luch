import QtQuick
import QtTest
import "../../ui" as UI

TestCase {
    name: "IconResolver"

    Component {
        id: iconComponent
        UI.IconResolver { size: 48 }
    }

    function test_iconAndFallback() {
        if (Qt.platform.os !== "linux")
            skip("Exercises the Linux icon resolver")

        const image = Qt.resolvedUrl("../../assets/luch.svg").toString()
        const file = decodeURIComponent(image.slice("file://".length))
        const resolver = createTemporaryObject(iconComponent, this, { name: file })
        verify(resolver)
        tryCompare(resolver, "found", true)
        compare(resolver.path.toString(), image)

        resolver.name = "luch-missing-test-icon"
        tryCompare(resolver, "found", false)
        compare(resolver.path.toString(), "")
    }
}
