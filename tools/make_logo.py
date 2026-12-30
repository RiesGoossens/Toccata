"""Makes the picture and the Windows icon from resources/logo/toccata.svg.

Needs Pillow and Chromium. Run it from the repository's folder after changing the SVG:
python tools/make_logo.py path/to/chromium
"""
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

folder = Path("resources/logo")
sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
large = 1024

with tempfile.TemporaryDirectory() as work:
    page = Path(work, "logo.html")
    svg = (folder / "toccata.svg").read_text()
    page.write_text(f"<style>*{{margin:0}} svg{{display:block;width:{large}px}}</style>{svg}")
    shot = Path(work, "logo.png")
    subprocess.run([sys.argv[1], "--headless", "--no-sandbox", "--default-background-color=00000000", "--hide-scrollbars",
                    f"--window-size={large},{large + 200}", f"--screenshot={shot}", page.as_uri()], check=True)
    logo = Image.open(shot).convert("RGBA").crop((0, 0, large, large))

icons = [logo.resize((size, size), Image.Resampling.LANCZOS) for size in sizes]
logo.resize((512, 512), Image.Resampling.LANCZOS).save(folder / "toccata.png", optimize=True)
icons[-1].save(folder / "toccata.ico", format="ICO", bitmap_format="bmp", sizes=[(s, s) for s in sizes], append_images=icons[:-1])
