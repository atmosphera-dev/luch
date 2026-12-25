import QtQuick
import QtTest
import "../../ui" as UI
import "../../ui/decompose.js" as Decompose

TestCase {
    name: "UrlDisplay"

    UI.PickerMetrics { id: testMetrics }
    UI.TargetFooter { id: footer; metrics: testMetrics; width: 800 }
    UI.DissectionPanel {
        id: panel
        metrics: testMetrics
        expanded: true
        domainParser: realUrlTools
    }

    // Fields a row leaves out are expected to be absent from the URL.
    function test_parts_data() {
        return [
            { tag: "empty", url: "" },
            { tag: "host only", url: "https://example.com", scheme: "https://", host: "example.com",
              hostOrDir: "example.com" },
            { tag: "root", url: "http://example.com/", scheme: "http://", host: "example.com",
              hostOrDir: "example.com", path: "/", tail: "/" },
            { tag: "case, user info, default port", url: "HTTPS://User:Secret@EXAMPLE.com:443/A/b",
              scheme: "https://", host: "example.com", hostOrDir: "example.com", port: 443,
              path: "/A/b", middle: "/A", tail: "/b" },
            { tag: "other port", url: "http://example.com:443/", scheme: "http://", host: "example.com",
              hostOrDir: "example.com:443", port: 443, path: "/", tail: "/" },
            { tag: "IPv6", url: "https://[2001:DB8::1]/a", scheme: "https://", host: "2001:db8::1",
              hostOrDir: "[2001:db8::1]", path: "/a", tail: "/a" },
            { tag: "IPv6 with port", url: "https://[::1]:8443", scheme: "https://", host: "::1",
              hostOrDir: "[::1]:8443", port: 8443 },
            { tag: "empty query", url: "https://example.com/?", scheme: "https://", host: "example.com",
              hostOrDir: "example.com", path: "/", tail: "/", query: "" },
            { tag: "empty fragment", url: "https://example.com/#", scheme: "https://", host: "example.com",
              hostOrDir: "example.com", path: "/", tail: "/#", fragment: "" },
            { tag: "question mark in fragment", url: "https://example.com/a#x?y", scheme: "https://",
              host: "example.com", hostOrDir: "example.com", path: "/a", tail: "/a#x?y", fragment: "x?y" },
            { tag: "escaped delimiters", url: "https://example.com/dir/a%2Fb%23c%3Fd?q=x%26y%3Dz%25+v#f%2Fg",
              scheme: "https://", host: "example.com", hostOrDir: "example.com",
              path: "/dir/a%2Fb%23c%3Fd", middle: "/dir", tail: "/a%2Fb%23c%3Fd?q=x%26y%3Dz%25+v#f%2Fg",
              query: "q=x%26y%3Dz%25+v", fragment: "f%2Fg" },
            { tag: "readable text", url: "https://example.com/a%20b/%E2%82%AC?caf%C3%A9=%41#%F0%9F%98%80",
              scheme: "https://", host: "example.com", hostOrDir: "example.com",
              path: "/a b/\u20ac", middle: "/a b", tail: "/\u20ac?caf\u00e9=A#\ud83d\ude00",
              query: "caf\u00e9=A", fragment: "\ud83d\ude00" },
            { tag: "local file", url: "file:///home/me/a%20b/page%231.html", scheme: "file://",
              path: "/home/me/a b/page%231.html", middle: "/home/me/a b", tail: "/page%231.html" },
            { tag: "file in the root", url: "file:///page.html", scheme: "file://",
              path: "/page.html", tail: "/page.html" }
        ]
    }

    function test_parts(row) {
        const expected = {
            scheme: row.scheme ?? "", host: row.host ?? "", hostOrDir: row.hostOrDir ?? "",
            port: row.port ?? -1, path: row.path ?? "", middle: row.middle ?? "",
            tail: row.tail ?? "", query: row.query ?? null, fragment: row.fragment ?? null
        }
        footer.presentedUrl = row.url
        panel.presentedUrl = row.url
        for (const field in expected) {
            compare(Decompose.decompose(row.url)[field], expected[field], field)
            compare(footer.parts[field], expected[field], "footer " + field)
        }
        compare(panel.rows[4].value, expected.path)
        compare(panel.rows[5].value, expected.query ? "?" + expected.query : "none")
        compare(panel.rows[6].value, expected.fragment ? expected.fragment : "none")
        compare(footer.Accessible.name, row.url)
    }

    function test_decoding_data() {
        return [
            { tag: "every reserved character", input: "%3A%2F%3F%23%5B%5D%40%21%24%26%27%28%29%2A%2B%2C%3B%3D%25" },
            { tag: "lowercase escapes", input: "%2f%3d" },
            { tag: "control bytes", input: "%00%09%0A%1F%7F%C2%85" },
            { tag: "not escapes", input: "100%/%2/%zz/%" },
            { tag: "overlong, surrogate, out of range", input: "%C0%AF%ED%A0%80%F4%90%80%80" },
            { tag: "cut short", input: "%E2%82" },
            { tag: "literal reserved", input: "/?#[]@!$&'()*+,;=:" },
            { tag: "bad next to good", input: "%FF%20ok%C3%28%41", shown: "%FF ok%C3%28A" },
            { tag: "unreserved", input: "%41%7E%2D%5F%2E", shown: "A~-_." },
            { tag: "two to four bytes", input: "%C3%A9%E2%82%AC%F0%9F%98%80", shown: "\u00e9\u20ac\ud83d\ude00" }
        ]
    }

    function test_decoding(row) {
        compare(Decompose.displayDecode(row.input), row.shown ?? row.input)
    }
}
