"""Encode the actual host test framebuffers as indexed PNGs (requires Pillow)."""
from pathlib import Path
from PIL import Image

palette = [0x131923, 0xfffef5, 0xf2c62e, 0xd83728, 0xff00ff, 0x205092, 0x24805a]
for name in ("poster", "night", "calendar", "offline"):
    frame = Path(f".pio/{name}.e6").read_bytes()
    assert len(frame) == 172800
    image = Image.frombytes("P", (480, 720), frame, "raw", "P;4")
    image.putpalette(b"".join(rgb.to_bytes(3, "big") for rgb in palette))
    image.save(f".pio/{name}.png")
