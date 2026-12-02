# Making a PULSE skin

A skin changes how PULSE **looks**: colours, corner radius, fonts, the transport icons, the spectrum gradient, and how the player's rows are **arranged** (their order, which ones show, the side of the clock…).
It is **data only** (a JSON file plus optional images and fonts): a skin never contains code and cannot run anything.
The worst a bad skin can do is look ugly, and PULSE then refuses it or goes back to the default.

> Skins in the Winamp `.wsz` format are not supported (yet). PULSE skins are their own, much simpler format.

## Make one in 10 minutes

1. Open PULSE, **View ▸ Skins… ▸ Open skins folder**. That folder is
   - Linux: `~/.local/share/pulse/skins`
   - Windows: `%APPDATA%\PULSE\skins`
2. Copy the folder [`docs/skin-template/my-skin`](skin-template/my-skin) into it and rename the copy
   (the folder name is the skin's id: letters, digits, `.`, `_`, `-`; up to 64 characters).
3. Open its `skin.json` in any text editor. Change `name`, then a few colours. Every value in the template is
   already the default look, and the notes (keys named `"//"`) say what is allowed.
4. Back in PULSE press **Refresh** in the skins dialog, click your skin: it is applied at once, no restart.
   Fix a typo, save, **Refresh**, click it again to see the change.
5. If something is wrong the skin appears greyed out in the list **with the reason** (`tokens.colors.text: invalid colour…`).

To share it, either give the folder away or zip it as `my-skin.pulseskin` (see [Packaging](#packaging)).

## What a skin looks like

```
my-skin/                 ← the folder name is the skin id
├─ skin.json             ← required
├─ preview.png           ← optional, shown in the selector
├─ icons/play.svg        ← optional, replaces a built-in icon
└─ fonts/MyFont.ttf      ← optional, then use its family name in tokens.fonts
```

Only files named in `skin.json` are ever read; anything else in the folder is ignored.

## `skin.json`

```json
{
  "schemaVersion": 1,
  "name": "My Skin",
  "author": "Your name",
  "version": "1.0.0",
  "license": "CC0-1.0",
  "description": "One line shown in the selector.",
  "preview": "preview.png",
  "assets": {
    "fonts": ["fonts/MyFont.ttf"],
    "icons": { "play": "icons/play.svg" }
  },
  "tokens": {
    "colors":  { "accent": "#FF8800" },
    "metrics": { "cornerRadius": 6 },
    "fonts":   { "fontFamily": "My Font" }
  },
  "layout": {
    "player": { "zones": ["display", "levels", "seek", "controls"], "margin": 8 }
  }
}
```

Required: `schemaVersion` (always `1`), `name` (1–60 characters) and `tokens` (it may be `{}`).
Everything else is optional (`layout` included). **A token you leave out keeps the default (Pulse Glass Dark) value**, so a skin can be three lines long.
Unknown keys are ignored (a skin made for a newer PULSE still loads), but a key that is known and **wrong** (a colour
that is not a colour, a number out of range) makes the whole skin unusable: PULSE says which one.

| Field | Rule |
|---|---|
| `name` | required, 1–60 characters |
| `author`, `license`, `description` | optional, one line each |
| `version` | optional: `1`, `1.2`, `1.2.3`, with an optional `-suffix` |
| `preview` | optional, a `.png` (≤ 1024 × 1024 px, ≤ 1 MiB). **320 × 180 px** looks right. Without it the selector draws a small sample from your colours |

### Colours (`tokens.colors`)

Written `#RGB`, `#RRGGBB` or `#RRGGBBAA` (**alpha last**, like CSS: `#FFFFFF1F` is white at 12 % opacity).

| Token | What it paints | Default |
|---|---|---|
| `glassTint` | The window background: a translucent tint over the blurred desktop. Lower the alpha for more see-through, raise it for a more solid look | `#14141F8C` |
| `solidTint` | The same background when blur is unavailable or "Reduce transparency" is on (use an almost opaque colour) | `#14141CF7` |
| `border` | Thin outlines of modules, cards and fields | `#FFFFFF1F` |
| `text` | Main text, icons, the digital clock | `#E8E8F0` |
| `textMuted` | Secondary text (labels, hints, tags) | `#A0A0B8` |
| `hover` | Highlight under the mouse | `#FFFFFF1A` |
| `pressed` | Highlight while pressed | `#FFFFFF2E` |
| `danger` | Destructive actions, errors | `#EC5A5F` |
| `focusRing` | Keyboard-focus outline | `#8B5CF6` |
| `accent` | Sliders' filled part, the active button, the current item | `#8B5CF6` |
| `spectrumStart`, `spectrumEnd` | The spectrum bars' gradient, bottom → top | `#8B5CF6`, `#22D3EE` |
| `shadowColor` | Drop shadow under floating windows | `#00000073` |
| `insetTint` | Recessed areas inside a module (clock display, slider wells, playlist). Use a darker shade than the glass on a dark skin, a faint dark veil on a light one | `#00000047` |

### Metrics (`tokens.metrics`)

Whole numbers, in device-independent pixels (milliseconds for `animationMs`).

| Token | Range | Default | Effect |
|---|---|---|---|
| `cornerRadius` | 0 – 32 | 12 | Rounding of windows and panels; `0` = square corners |
| `titleBarHeight` | 20 – 64 | 32 | Height of the title bar |
| `resizeGrip` | 2 – 16 | 6 | Width of the invisible resize border |
| `animationMs` | 0 – 1000 | 150 | Duration of colour/slide animations; `0` = instant |
| `shadowBlur` | 0 – 64 | 24 | Softness of the shadow |
| `shadowOffsetY` | −32 – 32 | 8 | How far the shadow falls (`0` = an even glow all around) |

### Fonts (`tokens.fonts`)

| Token | Used for | Default |
|---|---|---|
| `fontFamily` | All interface text | `Inter` |
| `fontFamilyDigital` | The digital clock and time displays | `JetBrains Mono` |

A family name that is **installed on the system**, **shipped with PULSE** (`Inter`, `JetBrains Mono`) or **provided by your skin**
(`assets.fonts`) works. A name that does not exist falls back to the system font, silently: check the spelling.

## Layout (`layout.player`)

A skin can arrange the **player module**, the one with the clock, the position bar, the volume and the buttons. It cannot
move anything else: the window, the equaliser and playlist (which stack under the player and can be reordered by the user),
the mini-player and the separate windows are the same in every skin. Leave `layout` out and the player looks like the default.

| Key | Values | Default | Effect |
|---|---|---|---|
| `zones` | an ordered list of `"display"`, `"seek"`, `"levels"`, `"controls"` | all four, in that order | The rows of the player, top to bottom. `display` (clock, title, spectrum) and `controls` (the buttons) are required; **leave `seek` or `levels` out to hide that row**. Each name at most once |
| `clock` | `"left"`, `"right"` | `"left"` | Side of the display the digital clock sits on |
| `displayHeight` | 84 – 160 | 100 | Height of the display (a taller one gives the spectrum more room) |
| `volumeBalance` | `"side"`, `"stacked"` | `"side"` | Volume and balance on one row, or on two |
| `buttons` | `"split"`, `"stacked"` | `"split"` | `split`: transport on the left, playlist / equaliser / shuffle / repeat on the right, one row. `stacked`: transport, then those four, both centred, two rows |
| `margin` | 6 – 24 | 12 | Space around the rows (the bottom edge gets two thirds of it) |

Every key is optional and a missing one keeps its default. As for the tokens, a key that is known and **wrong** (a name that is not in
the list, a row twice, a number out of range, no `display`) makes the whole skin unusable and PULSE says which; unknown keys are ignored.
The window follows: a skin whose player is 40 px taller makes the window 40 px taller while it is in use.
The keyboard (Tab) still visits the controls in the order they have in PULSE, not in the order you drew them.
`pulse-retro` puts volume and balance above the position bar; the template has the whole block, with notes.

## Icons

`assets.icons` maps a built-in icon name to an SVG file of your skin:

`chevron-down` `chevron-up` `copy` `eject` `list-music` `maximize-2` `minimize-2` `minus` `pause` `play` `repeat` `repeat-1`
`shuffle` `skip-back` `skip-forward` `sliders-vertical` `square` (also the Stop button) `x`

- Up to 64 icons; the names are exactly the ones above (`[a-z0-9-]`).
- Draw on a **24 × 24 `viewBox`**. Use `currentColor` for `fill` / `stroke`: PULSE replaces it with the colour the button needs
  (normal, hover, disabled…). An icon with fixed colours keeps them.
- An icon you do not provide, or that Qt cannot draw, stays the built-in one.
- Allowed: shapes, paths, groups, gradients, `<defs>` with `<use href="#id">`. **Refused**: `<script>`, `<style>`, `<image>`,
  `<foreignObject>`, `<iframe>`, `<a>`, any `on…` attribute, a DOCTYPE/entities, a `href` that is not `#id`. ≤ 64 KiB each.
- The built-in icons are [Lucide](https://lucide.dev) (ISC). Look at `skins/pulse-retro/icons/` for a skin that redraws six of them.

## Fonts

`assets.fonts`: up to 6 `.ttf` / `.otf` files (not collections), ≤ 3 MiB each. They are registered while the skin is in use and
released when another skin is chosen. **Check the font's licence allows redistribution** and put it next to the font file
(SIL OFL fonts are a good choice).

## Packaging

A folder works as it is. To send a single file, zip the **contents** of the folder and name it `<id>.pulseskin`:

```sh
cd my-skin && zip -r ../my-skin.pulseskin .        # Linux / macOS
# Windows: select the files inside my-skin, "Send to ▸ Compressed folder", rename to my-skin.pulseskin
```

`skin.json` may sit at the root of the archive or inside **one** top-level folder (what "zip this folder" produces), not deeper.
Drop the `.pulseskin` file into the skins folder like a folder skin. Archives are read in memory and never extracted to disk;
an archive with an unsafe path (`..`, absolute, drive letter, symbolic link), encryption, ZIP64, more than 256 entries, a file over
8 MiB or more than 40 MiB once inflated is refused as a whole.

## Good to know

- **Contrast.** The shipped skins are checked by an automated test (`test_skincontrast`, WCAG 2 ratios, on `solidTint` and on the recessed
  `insetTint` laid over it, over a white and over a black backdrop): `text`, `textMuted` and `danger` at least **4.5:1**, `focusRing` and
  `accent` at least **3:1**. Hold your skin to the same numbers. `glassTint` sits on a blurred wallpaper you do not control, so it cannot be
  guaranteed: the opaque `solidTint` is what "Reduce transparency" shows, and what has to be readable.
- **Same id as a built-in skin?** The built-in one wins; give yours another folder name.
- **Skin missing or broken at start-up?** PULSE starts with Pulse Glass Dark and tells you in the skins dialog; your choice is kept, so
  the skin comes back as soon as the folder is fixed.
- **Layout is the player module only** (see [Layout](#layout-layoutplayer)); where the equaliser and the playlist go is the user's choice, not the skin's.
- **Originality.** Make your own. Do not ship artwork, logos, names or fonts you do not have the right to redistribute, and do not copy
  the assets of other players. Put the licence of your skin in `license`.

## Skins shipped with PULSE

| Id | Look |
|---|---|
| `pulse-glass-dark` | The default: dark frosted glass, violet accent, violet → cyan spectrum |
| `pulse-neon` | Deep violet glass, neon violet edges and glow, magenta accent, violet → cyan spectrum, cyan focus ring |
| `pulse-light` | Bright frosted glass, dark text, violet accent, violet → blue spectrum |
| `pulse-retro` | A nod to classic desktop players: square corners, slim title bar, monospace everywhere, green LCD accent, green → amber spectrum, chunky transport icons, no animation, volume and balance above the position bar |

They live in [`skins/`](../skins) and are good examples to read: `pulse-retro` shows icons and a layout, `pulse-neon` a coloured shadow used as a glow.
Anything a built-in skin does, a skin of yours can do.
