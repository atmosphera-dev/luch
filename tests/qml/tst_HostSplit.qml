import QtQuick
import QtTest
import "../../ui" as UI

TestCase {
    name: "HostSplit"

    UI.PickerMetrics { id: testMetrics }
    UI.DissectionPanel {
        id: panel
        metrics: testMetrics
        expanded: true
        domainParser: realUrlTools
    }

    // xn--55qx5d.cn is itself a public suffix, listed in Unicode.
    function test_rows_keep_the_spelling_of_the_url_data() {
        const suffix = "\u516c\u53f8.cn"
        return [
            { tag: "bare", url: "https://example.com/", host: "none", domain: "example.com" },
            { tag: "subdomain", url: "https://www.example.com/", host: "www.", domain: "example.com" },
            { tag: "trailing dot", url: "https://www.example.com./", host: "www.", domain: "example.com" },
            { tag: "ACE suffix", url: "https://a.shop.xn--55qx5d.cn/", host: "a.", domain: "shop.xn--55qx5d.cn" },
            { tag: "Unicode suffix", url: "https://a.shop." + suffix + "/", host: "a.", domain: "shop." + suffix },
            { tag: "Unicode bare", url: "https://shop." + suffix + "/", host: "none", domain: "shop." + suffix },
            { tag: "Unicode prefix", url: "https://b\u00fccher.example.com/", host: "b\u00fccher.", domain: "example.com" },
            { tag: "wide dots", url: "https://a\u3002example\uff0ecom/", host: "a.", domain: "example.com" },
            { tag: "suffix only", url: "https://xn--55qx5d.cn/", host: "", domain: "" },
            { tag: "single label", url: "http://localhost/", host: "", domain: "" }
        ]
    }

    function test_rows_keep_the_spelling_of_the_url(row) {
        panel.presentedUrl = row.url
        compare(panel.rows[1].value, row.host)
        compare(panel.rows[1].dim, row.host === "none")
        compare(panel.rows[2].value, row.domain)
    }

    function test_split_falls_back_to_normalized_names() {
        compare(panel.splitHost("odd", "a.example.com", "example.com"),
                { prefix: "a.", domain: "example.com" })
        compare(panel.splitHost("a.test", "a.test", "example.com"),
                { prefix: "", domain: "example.com" })
    }
}
