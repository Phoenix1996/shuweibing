"""Generate the two application-only font weights from Google Fonts' Noto Sans SC."""

import re
import sys
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont


ROOT = Path(__file__).resolve().parent
FAMILY = "Mok Guard UI"


def ui_characters():
    # Keep text authored by this preview plus digits typed into its numeric fields.
    chars = set("0123456789")
    panel = (ROOT / "panel.slint").read_text(encoding="utf-8")
    panel = re.sub(r'\b(?:import|font-family)\s*[: ]\s*"[^"]+"', "", panel)
    panel = re.sub(r'@image-url\("[^"]+"\)', "", panel)
    rust = (ROOT / "src/main.rs").read_text(encoding="utf-8")
    for literal in re.findall(r'"([^"\r\n]*)"', panel + "\n" + rust):
        literal = re.sub(r"\\u\{[0-9a-fA-F]+\}|\{[a-zA-Z0-9_]+\}", "", literal)
        if literal.startswith("--") or literal == "windows":
            continue
        chars.update(literal)
    return chars


def build_font(source, weight, style):
    font = instantiateVariableFont(TTFont(source), {"wght": weight}, updateFontNames=True)
    postscript = f"MokGuardUI-{style}"
    names = {
        1: FAMILY,
        2: style,
        3: postscript,
        4: f"{FAMILY} {style}",
        6: postscript,
        16: FAMILY,
        17: style,
        21: FAMILY,
        22: style,
    }
    for record in font["name"].names:
        if record.nameID in names:
            record.string = names[record.nameID]
    options = subset.Options()
    options.name_IDs = ["*"]  # Retain original copyright and OFL notices.
    cutter = subset.Subsetter(options=options)
    chars = ui_characters()
    missing = {char for char in chars if ord(char) not in font.getBestCmap()}
    if missing:
        raise ValueError(f"Missing glyphs in Noto Sans SC: {sorted(missing)}")
    cutter.populate(text="".join(sorted(chars)))
    cutter.subset(font)
    destination = ROOT / "fonts" / f"MokGuard-{style}.ttf"
    font.save(destination)
    actual = set(TTFont(destination).getBestCmap())
    assert actual == {ord(char) for char in chars}
    print(f"{destination.name}: {len(actual)} characters, {destination.stat().st_size} bytes")


if __name__ == "__main__":
    source = Path(sys.argv[1])
    for weight, style in [(400, "Regular"), (600, "Semibold")]:
        build_font(source, weight, style)
