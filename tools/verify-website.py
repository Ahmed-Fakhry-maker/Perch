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


def check(name):
    """Every local link, including one to a section of a page, leads somewhere."""
    path = ROOT / "website" / name
    page = Page(path)
    for link in page.links:
        if link.startswith("https://"):
            continue
        file, _, anchor = link.partition("#")
        target = path.parent / file if file else path
        if target.is_dir():
            target = target / "index.html"
        assert target.is_file(), f"{name}: {link} is missing"
        assert not anchor or anchor in Page(target).ids, f"{name}: {link} is missing"
    return page


pages = [check(name) for name in ("index.html", "ar/index.html")]
for name, page in zip(("index.html", "ar/index.html"), pages):
    assert page.links.count(DOWNLOAD) == 2, f"{name}: expected two download buttons"
    # SignPath Foundation asks for a code signing policy with this exact sentence, and a privacy policy.
    assert "signing" in page.ids and "Free code signing provided by SignPath.io, certificate by SignPath Foundation." in page.text, f"{name}: the code signing policy is missing"
    assert "privacy/" in page.links, f"{name}: no link to the privacy policy"
assert pages[0].tags == pages[1].tags, "The English and Arabic pages have different structures."
policies = [check(name) for name in ("privacy/index.html", "ar/privacy/index.html")]
assert policies[0].tags == policies[1].tags, "The English and Arabic privacy policies have different structures."

version = re.search(r'"ProductVersion", "(\d+\.\d+\.\d+)', (ROOT / "resources/app.rc").read_text()).group(1)
assert f"Version {version}." in pages[0].text and f"الإصدار {version}." in pages[1].text, f"The pages do not show version {version}."
print("PASS: website files, links, download buttons, version, code signing and privacy policies, and matching English and Arabic pages.")
