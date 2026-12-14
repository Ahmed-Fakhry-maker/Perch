"""Check the website: local files exist, both languages match, and the version is the one being built."""
from html.parser import HTMLParser
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
DOWNLOAD = "https://github.com/Ahmed-Fakhry-maker/Perch/releases/latest/download/PerchSetup.exe"


class Page(HTMLParser):
    def __init__(self, path):
        super().__init__()
        self.tags, self.links, self.ids = [], [], set()
        self.text = path.read_text(encoding="utf-8")
        self.feed(self.text)

    def handle_starttag(self, tag, attributes):
        values = dict(attributes)
        if tag not in ("b", "span", "code"):  # wording may differ between languages
            self.tags.append((tag, values.get("class"), values.get("id")))
        assert tag != "img" or "alt" in values, "An image has no alt text."
        self.links += [values[name] for name in ("href", "src") if name in values]
        self.ids.add(values.get("id"))


pages = []
for name in ("index.html", "ar/index.html"):
    path = ROOT / "website" / name
    page = Page(path)
    for link in page.links:
        if link.startswith("#"):
            assert link[1:] in page.ids, f"{name}: {link} is missing"
        elif not link.startswith("https://"):
            target = path.parent / link
            assert (target / "index.html" if link.endswith("/") else target).is_file(), f"{name}: {link} is missing"
    assert page.links.count(DOWNLOAD) == 2, f"{name}: expected two download buttons"
    pages.append(page)
assert pages[0].tags == pages[1].tags, "The English and Arabic pages have different structures."

version = re.search(r'"ProductVersion", "(\d+\.\d+)', (ROOT / "resources/app.rc").read_text()).group(1)
assert f"Version {version}." in pages[0].text and f"الإصدار {version}." in pages[1].text, f"The pages do not show version {version}."
print("PASS: website files, links, download buttons, version and matching English and Arabic pages.")
