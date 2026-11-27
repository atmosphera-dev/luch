.pragma library

// Clockwise orthogonal outline with rounded convex and concave corners.
// The same flattened quarter circles feed both the antialiased paint path
// and the conservative integer scan converter below.
function outline(face, top, bottom, rail, metrics) {
    const points = []
    const l = face.x, r = l + face.width, t = face.y, b = t + face.height
    const c = metrics.faceRadius, d = metrics.drawerRadius
    const j = metrics.joinRadius, s = metrics.railRadius
    const add = (x, y, radius) => points.push({ x: x, y: y, radius: radius })
    add(l, t, c)
    if (top.height > 0) {
        add(top.x, t, j)
        add(top.x, top.y, d)
        add(top.x + top.width, top.y, d)
        add(top.x + top.width, t, j)
    }
    add(r, t, c)
    add(r, b, c)
    if (bottom.height > 0) {
        add(bottom.x + bottom.width, b, j)
        add(bottom.x + bottom.width, bottom.y + bottom.height, d)
        add(bottom.x, bottom.y + bottom.height, d)
        add(bottom.x, b, j)
    }
    add(l, b, c)
    if (rail.height > 0) {
        add(l, rail.y + rail.height, j)
        add(rail.x, rail.y + rail.height, s)
        add(rail.x, rail.y, s)
        add(l, rail.y, j)
    }

    const round = []
    for (let i = 0; i < points.length; ++i) {
        const p = points[i], prev = points[(i + points.length - 1) % points.length]
        const next = points[(i + 1) % points.length]
        const r1 = Math.abs(prev.x - p.x) + Math.abs(prev.y - p.y)
        const r2 = Math.abs(next.x - p.x) + Math.abs(next.y - p.y)
        const radius = Math.min(p.radius, r1 / 2, r2 / 2)
        const ax = Math.sign(prev.x - p.x), ay = Math.sign(prev.y - p.y)
        const bx = Math.sign(next.x - p.x), by = Math.sign(next.y - p.y)
        for (let k = 0; k <= 8; ++k) {
            const angle = k * Math.PI / 16
            const a = radius * (1 - Math.sin(angle))
            const b = radius * (1 - Math.cos(angle))
            round.push({ x: p.x + a * ax + b * bx, y: p.y + a * ay + b * by })
        }
    }
    return round
}

function spanAt(points, y) {
    let left = Infinity, right = -Infinity
    for (let i = 0; i < points.length; ++i) {
        const a = points[i], b = points[(i + 1) % points.length]
        if ((a.y <= y && b.y > y) || (b.y <= y && a.y > y)) {
            const x = a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y)
            left = Math.min(left, x)
            right = Math.max(right, x)
        }
    }
    return [left, right]
}

// All horizontal cuts of this outline are contiguous. Bound each slice at
// its endpoints and all vertices in between (linear edges have no other
// extrema); merge equal adjacent spans for a small Wayland region request.
function blurRects(points) {
    const ys = points.map(p => p.y).sort((a, b) => a - b)
    const result = []
    const epsilon = 1e-6 // one-sided limits at horizontal edges
    let next = 0
    for (let y = Math.ceil(ys[0]); y < Math.floor(ys[ys.length - 1]); ++y) {
        const samples = [y + epsilon, y + 1 - epsilon]
        while (next < ys.length && ys[next] <= y) ++next
        while (next < ys.length && ys[next] < y + 1) {
            const v = ys[next++]
            samples.push(Math.max(y + epsilon, v - epsilon), Math.min(y + 1 - epsilon, v + epsilon))
        }
        let left = -Infinity, right = Infinity
        for (const sample of samples) {
            const span = spanAt(points, sample)
            left = Math.max(left, span[0])
            right = Math.min(right, span[1])
        }
        const x = Math.ceil(left), width = Math.floor(right) - x
        if (width <= 0) continue
        const last = result[result.length - 1]
        if (last && last.x === x && last.width === width && last.y + last.height === y)
            ++last.height
        else
            result.push({ x: x, y: y, width: width, height: 1 })
    }
    return result
}
