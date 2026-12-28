# tinyAQ enclosure

A two-part case for the SEN66, the NanoC6 and a 1.3" OLED: a **base** (front, sides and bottom) and an L-shaped **cover** (back and top) that slides on from behind and clips in. It measures 58.8 x 26.5 x 65.1 mm.

## Printing

The files are in [`TinyAQ/print/`](TinyAQ/print/). They are designed for a 0.6 mm nozzle and 0.3 mm layers, without supports. They are saved in their assembled position, so turn them in your slicer:

| File | Place on the bed |
| --- | --- |
| `tinyaq_base.stl` | front face down |
| `tinyaq_cover.stl` | back face down |
| `tinyaq_coupon_oled_rails.stl` | front face down |

Print the small `coupon_oled_rails` piece first. It is a quick test of whether your OLED fits its rails and window.

## Will it fit your parts?

The clearances are tight (0.1 mm around the sensor and the OLED), and modules vary between makers. Measure yours against the sizes these print files were made for:

| Part | Size |
| --- | --- |
| SEN66 | 54.95 x 25.5 mm across the face |
| OLED module (1.3", 4-pin) | 35.5 x 33.6 mm board, 3.15 mm from the front of the glass to the back of the board |
| NanoC6 | 23.5 x 12 x 9.45 mm |
| NanoC6 with the Grove plug latch | 11 mm tall |

## Assembly

1. Place the SEN66 in the bottom of the base with its openings facing the front openings: outlet on the left, inlets on the right, seen from the front. Lead its cable up through the notch in the shelf.
2. Slide the OLED into its rails from the top, glass towards the window.
3. Plug the Grove cable into the NanoC6. Lower the NanoC6 in about 9 mm to the right of its final position, button facing up, then slide it left until its USB-C end is under the ledge and against the wall.
4. The regulator board hangs on its wires behind the right half of the OLED. Insulate it so that nothing can short.
5. Slide the cover on from the back until both side clips snap in.

The flat back can take adhesive strips for wall mounting.

## Changing the design

`TinyAQ/` is an Autodesk Fusion script.

1. In Fusion, open **Utilities > Add-Ins > Scripts and Add-Ins**, add the `TinyAQ` folder and run it. It builds the design and writes the print files to `TinyAQ/print/`, replacing the ones there.
2. To change a size, open **Modify > Change Parameters**, edit the value and run the script again. It rebuilds the same design in place.

A new design starts from the SEN66 datasheet size (55.2 x 25.6 mm). To reproduce the print files here, set `sensorLength` to 54.95 mm and `sensorHeight` to 25.5 mm.

Every parameter is described at the top of [`TinyAQ/enclosure.py`](TinyAQ/enclosure.py).

Optional: to see the real sensor in the model, download `PS_CD_SEN6x_D1.STEP` from the [SEN66 product page](https://sensirion.com/products/catalog/SEN66) and put it in `TinyAQ/`. It is only a visual reference, and it is Sensirion's file, so it is not included here.
