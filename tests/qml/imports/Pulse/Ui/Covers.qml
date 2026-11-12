pragma Singleton
import QtQuick
// Stand-in for the C++ `Covers` singleton: no image provider here, so a test that wants a cover to arrive gives
// `testImage` (a file next to the tests); without it no picture is ever found, as for a file with no cover.
QtObject {
    property url testImage: ""
    property var requested: []
    function url(path) {
        if (path === "")
            return ""
        requested.push(path) // in place: assigning the property from a binding would loop
        return testImage
    }
}
