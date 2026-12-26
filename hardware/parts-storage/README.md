# Parts storage

A 3D-printable drawer tower for the bench, to keep components sorted while building the computer. Cabinets stack on
dovetail tracks, so you can add more. Every drawer has a 4 x 4 [Gridfinity](https://gridfinity.xyz/) grid.

![The drawer tower from four sides](preview.png)

> **Untested.** Nothing here has been printed, and the fits have only been checked on the model. Print the fit test first.
>
> **Keep it away from young children.** The drawers have no child lock, and small parts are a choking hazard. Heavy
> drawers could tip the tower when open, so screw it to the shelf through the four holes in the base.

The tower is about 176 mm wide, 205 mm deep and 207 mm tall. The full set takes about 1.7 kg of PLA, and no part should
need supports on a 225 x 225 mm bed.

## Print this first

Print `1-fit-test-ring.stl`, one `drawer-shallow.stl` and one `bin-1x1-small-parts.stl`, about 120 g in total. The ring is
the front slice of a cabinet. Check that:

- the drawer slides through it, catches on the stop and lifts out
- the bin drops into the drawer's grid

If a fit is tight or loose, adjust the gaps in `source/` before printing the cabinets.

## Full set

| File in `stl/` | Copies | For |
| --- | --- | --- |
| `cabinet-3-shallow-drawers.stl` | 1 | Top cabinet |
| `cabinet-2-deep-drawers.stl` | 1 | Bottom cabinet |
| `drawer-shallow.stl` | 3 | Resistors, transistors and chips, capacitors |
| `drawer-deep.stl` | 2 | Servos and boards, patch cables |
| `bin-1x2-resistors-two-lanes.stl` | 8 | Resistors, 16 values |
| `bin-1x1-small-parts.stl` | 16 | Transistors, LEDs, chips |
| `bin-1x2-capacitors.stl` | 8 | Capacitors |
| `bin-2x2-servos-boards.stl` | 4 | Servos and boards |
| `bin-4x2-cables.stl` | 2 | Patch cables |

`parts-storage.step` is the whole tower for any CAD program. `source/` is the editable design in Partdown, the text format
of Claude's 3D Builds.
