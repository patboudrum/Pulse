pragma Singleton
import QtQuick
// Stand-in for the C++ `DisplayFormat`: the same shape of text (`mm:ss`, `-mm:ss`, `--:--`), without the edge cases.
QtObject {
    function two(n) { return (n < 10 ? "0" : "") + n }
    function clock(position, duration, remaining) {
        if (remaining && duration <= 0)
            return "--:--"
        const t = remaining ? Math.ceil(duration - position) : Math.floor(position)
        return (remaining ? "-" : "") + two(Math.floor(t / 60)) + ":" + two(t % 60)
    }
}
