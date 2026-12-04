# Clockwork Cavern artwork provenance

The original illustrations were generated with the built-in image generation tool for Kilix Pinball and are released under the project's MIT license. The asset-specific prompts are recorded in [prompts.json](prompts.json).

| File | Source and preparation | Runtime use |
| --- | --- | --- |
| `playfield.png` | A full-bleed engraved foundry print, center-cropped from 887 × 1774 and resampled to 780 × 1590 RGB | Printed bed beneath the colliders, lamp lenses and ramp |
| `backglass.png` | Kilix above the cavern works, resized from 1448 × 1086 to 1280 × 960 RGB | Landscape backbox with space above the tabby for the table name |
| `cabinet.png` | A 2172 × 724 enamel panel with engraved sunbursts, compressed vertically to a 780 × 78 RGB strip | Lockdown plate fitted to the cabinet width |
| `bumper_cap.png` | Overhead enamel turbine, cropped to the visible alpha bounds of the 1254 × 1254 source and fitted inside a 124 px square on a transparent 128 × 128 canvas | Cap above each bumper skirt |
| `scoop_forge.png` | Riveted furnace mouth with recessed embers, 160 × 160 RGBA | Forge scoop |
| `kilix_face.png` | Front-facing tabby with goggles and teal scarf, 256 × 256 RGBA | Character portrait |
| `icon.png` | Kilix and a silver ball inside a copper rim, 256 × 256 RGBA | Application icon |

Pillow used Lanczos resampling for the shipped sizes. The scoop, portrait and icon come from the original set of 1254 × 1254 sprite sources. Their preparation included alpha cleanup and centered fitting, with circular masks on the scoop and icon. The portrait and icon used the original release's backglass as a character reference.
