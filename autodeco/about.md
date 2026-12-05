# Auto Decorator

Select some blocks in the editor, press **K**, pick a style, hit **Decorate!**

## The 7 styles
| Style | What it builds |
|---|---|
| **Neon Tiles** | every block becomes a dark tile with a glowing frame, magenta cores, bloom rings, light-tube edges and antenna spikes |
| **Thorn Crown** | dense rows of obsidian spikes with glowing violet edges, fanned and staggered, fangs below, thorns on the sides |
| **Fortress Plates** | nested steel plates with gold inlay and rivets, crenellated battlements on top, side pillars, gold fangs below |
| **Crystal Spires** | towering ice-spike clusters with bright cores, icicles, faceted insets and frost glints |
| **Gilded Trim** | gold rails with rhombus gems, mini-spike filigree, chandelier pendants and framed checker panels |
| **Circuit Tiles** | PCB tiles with chips and via pads, neon traces ending in solder pads |
| **Ember Rise** | molten edge, rising streaks and sparks, charred spikes and cracked glowing tiles |

## How it works
- Pieces are real blocks, spikes and a soft glow dot, stretched, rotated and tinted. Tiles reuse the block you selected.
- Every object gets the **No Touch** flag (object key 121), so it is decoration only and can never kill or block the player.
- Solid colours are opaque channels, glows are additive blending channels, so layers stack into light.
- Everything lives on layers behind the player. Colour triggers that define the palette sit to the left of your selection; each run uses a fresh block of channels.
- Fully undoable (Ctrl+Z). New objects are selected afterwards so you can move them.

## Controls
- **K** open / close (also the DECO button in the editor), **Enter** decorate, **Esc** close
- Sliders: Density, Size, Hue shift. **Reroll** for a new random arrangement.
