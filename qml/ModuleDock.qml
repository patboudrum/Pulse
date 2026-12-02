import QtQuick

// The order and the places of the stacked modules, and what happens while one is dragged to another
// place. No picture of its own: `Main.qml` puts each module at `yOf(id)`.
//
//   order    ["equalizer", "playlist", "library", "albumart", "lyrics", "bigclock", "waveform"]    top to bottom
//   heights  { equalizer: 178, playlist: 260, library: 330, bigclock: 120, waveform: 96 }    a hidden module counts for 0
//            (the album art and the lyrics sit beside the stack, not in it: no height here)
//
//   begin(id)      a drag starts: the module leaves its place, the others stay where they are
//   drag(dy)       the dragged module follows the pointer, `dy` pixels down from where it was (kept inside the stack)
//   end()          drop: the module snaps into the free slot, and `reordered` carries the new order
//
// The slot is the *magnet*: while dragging, the other modules make room at once for where the module
// would land (see `slotOrder`), and a drop settles it there. Nothing is written until the drop.
Item {
    id: root

    property var order: []
    property var heights: ({})

    readonly property bool dragging: draggedId !== ""
    property string draggedId: ""
    // Top edge of the dragged module, in the dock's coordinates, and where it was when the drag began.
    property real dragTop: 0
    property real dragStart: 0

    // The order the stack is laid out in: `order`, or what a drop now would give.
    readonly property var shownOrder: dragging ? slotOrder(draggedId, dragTop) : order
    readonly property real totalHeight: sum(order, order.length)

    signal reordered(var newOrder)

    function heightOf(id) {
        const h = heights[id]
        return h === undefined ? 0 : h
    }

    function sum(ids, count) {
        let total = 0
        for (let i = 0; i < count; ++i)
            total += heightOf(ids[i])
        return total
    }

    // The order a module dropped with its top edge at `top` would give. A neighbour is passed when the
    // dragged edge that leads (the top going up, the bottom going down) crosses the neighbour's middle,
    // judged on the places the modules have before the drag: a tall module can thus get above a short
    // one, and the rule is the same going back, so nothing flips back and forth around the line.
    // Hidden modules (no body) stay on the side they were.
    function slotOrder(id, top) {
        const from = order.indexOf(id)
        const bottom = top + heightOf(id)
        const above = []      // stay above
        const passedAbove = []   // were above, now below
        const below = []      // stay below
        const passedBelow = []   // were below, now above
        let y = 0
        for (let i = 0; i < order.length; ++i) {
            const h = heightOf(order[i])
            const middle = y + h / 2
            y += h
            if (i === from)
                continue
            if (i < from)
                (h > 0 && top < middle ? passedAbove : above).push(order[i])
            else
                (h > 0 && bottom > middle ? passedBelow : below).push(order[i])
        }
        return above.concat(passedBelow, [id], passedAbove, below)
    }

    // Where a module is drawn.
    function yOf(id) {
        if (id === draggedId) {
            const room = Math.max(0, totalHeight - heightOf(id))
            return Math.min(Math.max(dragTop, 0), room)
        }
        const ids = shownOrder
        const index = ids.indexOf(id)
        return index < 0 ? 0 : sum(ids, index)
    }

    // The keyboard's move: `id` passes the next module in the direction (-1 up, +1 down) that is shown (a hidden one
    // has no place to pass). `reordered` carries the new order; false if there is nowhere to go.
    function step(id, direction) {
        const from = order.indexOf(id)
        if (dragging || from < 0 || heightOf(id) <= 0)
            return false
        let to = from + direction
        while (to >= 0 && to < order.length && heightOf(order[to]) <= 0)
            to += direction
        if (to < 0 || to >= order.length)
            return false
        const result = order.slice()
        result.splice(from, 1)
        result.splice(to, 0, id)
        reordered(result)
        return true
    }

    function begin(id) {
        if (dragging || order.indexOf(id) < 0)
            return
        dragStart = sum(order, order.indexOf(id))
        dragTop = dragStart
        draggedId = id
    }

    function drag(dy) {
        if (dragging)
            dragTop = dragStart + dy
    }

    function end() {
        if (!dragging)
            return
        const result = shownOrder
        draggedId = ""
        if (result.join() !== order.join())
            reordered(result)
    }
}
