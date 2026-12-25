// Pure JS URL decomposition for display: the footer and the anatomy panel
// render any flat URL through it. Launch and copy use the URL itself.
//
//   scheme    = "<scheme>://"
//   hostOrDir = host[:port]  (port only when non-default)
//   middle    = path-left of the last '/'
//   tail      = "/" + last path segment + query + fragment
//
//   - host is lowercased, userinfo stripped, port dropped when it
//     equals the scheme default (80/https 443); hostOrDir keeps the
//     brackets of an IPv6 host
//   - the URL is split first and each part is made readable afterwards, so
//     an escaped delimiter never looks like structure
//   - query and fragment are null when absent and "" when empty; the tail
//     shows a non-empty query, and '#' whenever it is present
.pragma library

// Characters with a meaning in URLs, and '%' itself. Shown decoded, they
// would make the URL read as a different one.
const _reserved = ":/?#[]@!$&'()*+,;=%"

function _staysEscaped(character) {
    const code = character.charCodeAt(0)
    // Half a surrogate pair is not a character; the engine lets it through.
    if (character.length === 1 && code >= 0xd800 && code <= 0xdfff)
        return true
    return code < 0x20 || (code >= 0x7f && code <= 0x9f)
        || _reserved.indexOf(character) >= 0
}

// Number of bytes in the UTF-8 character that starts with this byte. A byte
// that cannot start one counts as 1 and then fails to decode.
function _utf8Length(lead) {
    return lead >= 0xf0 ? 4 : lead >= 0xe0 ? 3 : lead >= 0xc0 ? 2 : 1
}

// Decodes one character at a time, so one bad escape does not keep the rest
// of the text unreadable.
function displayDecode(text) {
    let shown = ""
    let at = 0
    while (at < text.length) {
        const escape = text.slice(at, at + 3)
        if (!/^%[0-9a-f]{2}$/i.test(escape)) {
            shown += text.charAt(at)
            at += 1
            continue
        }
        const bytes = _utf8Length(parseInt(escape.slice(1), 16))
        const encoded = text.slice(at, at + 3 * bytes)
        let character = ""
        try {
            character = decodeURIComponent(encoded)
        } catch (e) {
            // not UTF-8: stays as written
        }
        if (character === "" || _staysEscaped(character)) {
            shown += escape
            at += 3
        } else {
            shown += character
            at += encoded.length
        }
    }
    return shown
}

function decompose(urlString) {
    const s = String(urlString)
    if (s === "")
        return { scheme: "", hostOrDir: "", middle: "", tail: "",
                 host: "", port: -1, path: "", query: null,
                 fragment: null }

    let rest = s
    let scheme = ""
    const schemeEnd = rest.indexOf("://")
    if (schemeEnd > 0) {
        scheme = rest.slice(0, schemeEnd).toLowerCase() + "://"
        rest = rest.slice(schemeEnd + 3)
    }

    // authority ends at the first '/', '?' or '#'
    let authorityEnd = rest.length
    for (let i = 0; i < rest.length; i++) {
        const c = rest.charAt(i)
        if (c === "/" || c === "?" || c === "#") {
            authorityEnd = i
            break
        }
    }
    const authority = rest.slice(0, authorityEnd)
    const remainder = rest.slice(authorityEnd)

    // userinfo (up to the last '@') is not rendered
    let hostPart = authority
    const at = hostPart.lastIndexOf("@")
    if (at >= 0)
        hostPart = hostPart.slice(at + 1)

    // port: after ']' for [v6] hosts, else after the last ':'
    let host = hostPart
    let port = -1
    let bracketed = false
    if (hostPart.indexOf("[") === 0) {
        const close = hostPart.indexOf("]")
        if (close >= 0) {
            host = hostPart.slice(1, close)
            bracketed = true
            const colon = hostPart.indexOf(":", close)
            if (colon >= 0 && /^\d+$/.test(hostPart.slice(colon + 1)))
                port = parseInt(hostPart.slice(colon + 1), 10)
        }
    } else {
        const colon = hostPart.lastIndexOf(":")
        if (colon >= 0 && /^\d+$/.test(hostPart.slice(colon + 1))) {
            host = hostPart.slice(0, colon)
            port = parseInt(hostPart.slice(colon + 1), 10)
        }
    }
    host = host.toLowerCase()
    let hostOrDir = bracketed ? "[" + host + "]" : host
    if (port !== -1) {
        const defaultPort = scheme === "https://" ? 443 : 80
        if (port !== defaultPort)
            hostOrDir += ":" + port
    }

    // fragment first ('#' has precedence for query splitting)
    let hashPart = null
    let queryPart = null
    let body = remainder
    const hash = body.indexOf("#")
    if (hash >= 0) {
        hashPart = body.slice(hash + 1)
        body = body.slice(0, hash)
    }
    const question = body.indexOf("?")
    if (question >= 0) {
        queryPart = body.slice(question + 1)
        body = body.slice(0, question)
    }

    const path = displayDecode(body)
    const lastSlash = path.lastIndexOf("/")
    const middle = lastSlash > 0 ? path.slice(0, lastSlash) : ""
    let tail = path.length === 0 ? "" : "/" + path.slice(lastSlash + 1)
    let query = null
    let fragment = null
    if (queryPart !== null) {
        query = displayDecode(queryPart)
        if (query !== "")
            tail += "?" + query
        else
            query = ""
    }
    if (hashPart !== null) {
        fragment = displayDecode(hashPart)
        tail += "#" + fragment
    }

    return { scheme: scheme, hostOrDir: hostOrDir, middle: middle,
             tail: tail, host: host, port: port, path: path,
             query: queryPart !== null ? query : null,
             fragment: hashPart !== null ? fragment : null }
}
