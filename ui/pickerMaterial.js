.pragma library

// Subtract one cut from a non-overlapping list of rectangles. The top and
// bottom strips span the original width; side strips span only the cut's y.
function subtract(regions, cut) {
    const result = []
    for (const r of regions) {
        const right = r.x + r.width, bottom = r.y + r.height
        const l = Math.max(r.x, cut.x), t = Math.max(r.y, cut.y)
        const h = Math.min(right, cut.x + cut.width), b = Math.min(bottom, cut.y + cut.height)
        if (l >= h || t >= b) {
            result.push(r)
            continue
        }
        if (t > r.y) result.push(Qt.rect(r.x, r.y, r.width, t - r.y))
        if (b < bottom) result.push(Qt.rect(r.x, b, r.width, bottom - b))
        if (l > r.x) result.push(Qt.rect(r.x, t, l - r.x, b - t))
        if (h < right) result.push(Qt.rect(h, t, right - h, b - t))
    }
    return result
}

function partition(face, top, bottom, rail, opening, dividers, width, height, contactReach, rimWidth) {
    const edge = face.x, base = face.y + face.height
    const topContact = Math.min(top.height, contactReach)
    const bottomContact = Math.min(bottom.height, contactReach)
    const faceBands = {
        top: Qt.rect(edge, face.y - topContact, face.width, topContact),
        bottom: Qt.rect(edge, base, face.width, bottomContact),
        topLip: Qt.rect(top.x, face.y, top.width, topContact > 0 ? rimWidth : 0),
        bottomLip: Qt.rect(bottom.x, base - rimWidth, bottom.width, bottomContact > 0 ? rimWidth : 0)
    }
    const detail = [faceBands.top, faceBands.bottom, faceBands.topLip, faceBands.bottomLip]
    const railBands = { contacts: [], lips: [], dividers: [], opening: Qt.rect(0, 0, 0, 0) }
    let faceFlat = [Qt.rect(edge, 0, width - edge, height)], railFlat = []
    if (rail.height > 0) {
        const tail = rail.y + rail.height
        const start = opening.height > 0 ? opening.y : tail
        const end = start + opening.height
        const contact = Math.min(rail.width, contactReach)
        // Reach the canvas edges to include the clipped concave shoulders.
        railFlat = [Qt.rect(rail.x, 0, rail.width, height)]
        railBands.contacts = [Qt.rect(edge - contact, 0, contact, start),
                              Qt.rect(edge - contact, end, contact, height - end)]
        railBands.lips = [Qt.rect(edge, rail.y, rimWidth, start - rail.y),
                          Qt.rect(edge, end, rimWidth, tail - end)]
        railBands.opening = Qt.rect(rail.x, start, rail.width, end - start)
        detail.push(...railBands.contacts, ...railBands.lips, railBands.opening)
        for (const y of dividers) {
            const shadow = Qt.rect(rail.x, y - rimWidth, rail.width, y - rimWidth >= rail.y ? rimWidth : 0)
            const light = Qt.rect(rail.x, y, rail.width, y + rimWidth <= tail ? rimWidth : 0)
            railBands.dividers.push({ shadow: shadow, light: light })
            detail.push(shadow, light)
        }
    }
    for (const cut of detail) {
        faceFlat = subtract(faceFlat, cut)
        railFlat = subtract(railFlat, cut)
    }
    return { face: faceFlat, rail: railFlat, detail: detail, faceBands: faceBands, railBands: railBands }
}
