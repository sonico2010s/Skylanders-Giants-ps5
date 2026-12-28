# The pictures skylanders-portal's CMake turns into bytes to build in.
# Usage: gen-assets.py <skylanders-portal dir> <out dir>
import pathlib, sys
src, out = pathlib.Path(sys.argv[1]) / "assets", pathlib.Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
hexed = lambda p: "".join(f"0x{b:02x}," for b in p.read_bytes())
for name in ("menu_frame", "menu_bar", "menu_symbols", "setting_resolution"):
    (out / f"{name}_png.inc").write_text(hexed(src / f"{name}.png") + "\n")
(out / "prompt_art_png.inc").write_text("".join(
    f"const uint8_t kArt_{n}[] = {{{hexed(src / 'prompts_playstation' / (n + '.png'))}}};\n"
    for n in "cross circle square triangle start select l1 r1 l2 r2 l3 r3".split()))
# A font for the menus (DejaVu Sans, free licence), written next to the game at the start.
import os
fonts = pathlib.Path(os.environ.get("MENU_FONTS", "/usr/share/fonts/truetype/dejavu"))
for name, face in (("Regular", "DejaVuSans.ttf"), ("Bold", "DejaVuSans-Bold.ttf")):
    (out / f"font_{name.lower()}_ttf.inc").write_text(hexed(fonts / face) + "\n")
