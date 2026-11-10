// The skin selector: one card per skin, a click applies it, an unusable skin is greyed out and
// cannot be chosen, the list is read again when the dialog opens. Run by qmltestrunner against a
// stand-in for the C++ `SkinManager`.
import QtQuick
import QtTest
import Pulse.Ui

TestCase {
    id: tc
    name: "SkinsDialog"; when: windowShown; width: 600; height: 700; visible: true

    function skin(id, name, extra) {
        return Object.assign({
            id: id, name: name, author: "Me", version: "1.0", license: "MIT", description: "About " + name,
            builtin: false, valid: true, error: "", hasPreview: false, active: false, cornerRadius: 8,
            colors: { glassTint: "#80000000", solidTint: "#101018", border: "#333", text: "#eee", textMuted: "#999",
                      accent: "#f0f", spectrumStart: "#f0f", spectrumEnd: "#0ff" }
        }, extra || {});
    }

    SkinsDialog {
        id: dialog
    }

    function init() {
        SkinManager.skins = [
            skin("a", "Alpha", { active: true, builtin: true }),
            skin("b", "Beta"),
            skin("c", "Gamma", { valid: false, error: "skin.json: invalid JSON" })
        ];
        SkinManager.activeSkin = "a";
        SkinManager.failedSkin = "";
        SkinManager.failedReason = "";
        SkinManager.applied = [];
        SkinManager.rescans = 0;
        SkinManager.folderOpens = 0;
        dialog.open();
        tryVerify(() => dialog.opened);
        // Positioners lay their children out when the window renders its next frame.
        tryVerify(() => cards().length === 3 && cards()[2].y > 0);
    }
    function cleanup() {
        dialog.close();
        tryVerify(() => !dialog.visible);
    }

    // The cards are the dialog's focusable items with an accessible name.
    function cards() {
        const found = [];
        function walk(item) {
            for (let i = 0; i < item.children.length; ++i) {
                const child = item.children[i];
                if (child.Accessible.role === Accessible.RadioButton)
                    found.push(child);
                walk(child);
            }
        }
        walk(dialog.contentItem);
        return found;
    }
    function textsOf(item) {
        const found = [];
        function walk(it) {
            for (let i = 0; i < it.children.length; ++i) {
                const child = it.children[i];
                if (child.text !== undefined && child.visible)
                    found.push(child.text);
                walk(child);
            }
        }
        walk(item);
        return found;
    }

    function test_opening_reads_the_folders_again() {
        compare(SkinManager.rescans, 1);
    }

    function test_one_card_per_skin() {
        const list = cards();
        compare(list.length, 3);
        compare(list[0].Accessible.name, "Alpha");
        compare(list[1].Accessible.name, "Beta");
        compare(list[0].Accessible.checked, true);
        compare(list[1].Accessible.checked, false);
        verify(textsOf(list[0]).indexOf("In use") >= 0);
        verify(textsOf(list[1]).indexOf("In use") < 0);
        verify(textsOf(list[0]).some(t => t.indexOf("built in") >= 0));
        verify(textsOf(list[1]).some(t => t.indexOf("by Me") >= 0 && t.indexOf("version 1.0") >= 0));
    }

    function test_clicking_a_card_applies_the_skin() {
        const beta = cards()[1];
        mouseClick(beta);
        compare(SkinManager.applied, ["b"]);
    }

    function test_keyboard_applies_the_skin() {
        const beta = cards()[1];
        beta.forceActiveFocus();
        keyClick(Qt.Key_Return);
        compare(SkinManager.applied, ["b"]);
    }

    function test_unusable_skin_says_why_and_cannot_be_chosen() {
        const gamma = cards()[2];
        verify(!gamma.usable);
        verify(gamma.opacity < 1);
        verify(textsOf(gamma).some(t => t.indexOf("invalid JSON") >= 0));
        mouseClick(gamma);
        gamma.choose();
        compare(SkinManager.applied, []);
    }

    function test_failure_notice() {
        SkinManager.failedSkin = "zzz";
        SkinManager.failedReason = "no skin named zzz";
        verify(textsOf(dialog.contentItem).some(t => t.indexOf("zzz") >= 0 && t.indexOf("cannot be used") >= 0));
    }

    function test_the_user_folder_is_shown() {
        verify(textsOf(dialog.contentItem).some(t => t.indexOf(SkinManager.userDir) >= 0));
    }
}
