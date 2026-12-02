# Clockwork Cavern artwork provenance

## playfield.png

Painted base artwork for the pinball playfield, with Kilix in a cavern workshop and a brushed-metal shooter channel along the right edge.

Generated with the built-in image generation tool from the prompts in [prompts.json](prompts.json). The first prompt created the playfield composition. The second used the initial playfield as the edit target and the backglass as the character reference.

The generated 878 × 1792 image received a slight centered vertical crop to the target aspect ratio, then a Lanczos resize in Pillow to **780 × 1590 pixels**. The final PNG is opaque RGB.

Original artwork created for Kilix Pinball; released under the project's MIT license.

## backglass.png

Title illustration of Kilix standing in front of an amber furnace in the cavern workshop, with dark space above for the game's title overlay.

Generated with the built-in image generation tool from the prompt in [prompts.json](prompts.json).

The generated 1448 × 1086 image was resized in Pillow using Lanczos resampling to **1280 × 960 pixels**, preserving the full 4:3 composition. The final PNG is opaque RGB.

Original artwork created for Kilix Pinball; released under the project's MIT license.

## Painted sprites and icon

Each 1254 × 1254 source was generated with the built-in image generation tool from its prompt in [prompts.json](prompts.json). The portrait and icon used [backglass.png](backglass.png) as the character reference.

Pillow cleared faint alpha specks, cropped to the visible artwork, and resized with Lanczos resampling while keeping the original proportions. Each sprite was centered on a transparent square canvas. The cap, forge, and icon also received an antialiased circular alpha mask.

| File | Artwork | Final PNG |
| --- | --- | --- |
| `bumper_cap.png` | Overhead brass and copper valve-wheel bumper cap with domed amber glass | 128 × 128 RGBA, approximately 124 px diameter |
| `scoop_forge.png` | Overhead riveted iron furnace scoop with recessed glowing embers | 160 × 160 RGBA, approximately 150 px diameter |
| `kilix_face.png` | Front-facing head-and-shoulders portrait with brass goggles and a teal scarf | 256 × 256 RGBA |
| `icon.png` | Kilix and a silver pinball on a copper-rimmed dark-teal badge | 256 × 256 RGBA |

Original artwork created for Kilix Pinball; released under the project's MIT license.
