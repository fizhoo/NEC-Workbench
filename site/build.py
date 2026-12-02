#!/usr/bin/env python3
"""Build the NEC Workbench website into a folder Apache can serve.

    python3 build.py --repo ~/NEC-Workbench --version 0.1.0-alpha.3 --out ./public

--repo     a checkout of NEC-Workbench (check out the release tag first, so the
           online docs match the release)
--version  the release shown on the site and used for the download links
--out      the output folder; it is emptied and rebuilt
--site-url the public address, used for the link-preview image

Needs Python 3.8+ and pandoc.
"""

import argparse
import datetime
import html
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
TEMPLATES = HERE / "templates"
ASSETS = HERE / "assets"

# Pages built from the repository's docs/ folder: file, short title, description.
DOCS = [
    ("user-guide.md", "User guide",
     "How to use NEC Workbench: the main window, editing models, running analyses and reading results."),
    ("nec-card-support.md", "NEC card support",
     "Which NEC cards NEC Workbench reads, edits and passes to the solver."),
    ("nec-validation-reference.md", "Validation reference",
     "Every check the NEC Workbench model checker runs, and what each message means."),
]

TOC_TEMPLATE = "$toc$\n"


def read(path: Path) -> str:
    return path.read_text(encoding="utf-8")


def fill(text: str, values: dict) -> str:
    for key, value in values.items():
        text = text.replace("{{" + key + "}}", value)
    leftover = re.findall(r"\{\{(\w+)\}\}", text)
    if leftover:
        sys.exit(f"unfilled template values: {sorted(set(leftover))}")
    return text


def pandoc(source: Path, *args: str) -> str:
    result = subprocess.run(
        ["pandoc", "--from", "gfm", "--to", "html5", *args, str(source)],
        check=True, capture_output=True, text=True)
    return result.stdout


def fix_links(body: str, repo_blob: str) -> str:
    """Links between the shipped docs go to the built pages; any other
    relative link goes to the file on GitHub at this release."""
    names = {name for name, _, _ in DOCS}

    def replace(match):
        target = match.group(1)
        if re.match(r"^(https?:|mailto:|#)", target):
            return match.group(0)
        path, _, anchor = target.partition("#")
        name = Path(path).name
        if name in names:
            new = name[:-3] + ".html" + ("#" + anchor if anchor else "")
        else:
            new = f"{repo_blob}/docs/{path}" + ("#" + anchor if anchor else "")
        return f'href="{html.escape(new, quote=True)}"'

    return re.sub(r'href="([^"]+)"', replace, body)


def release_label(version: str) -> str:
    """'0.1.0-alpha.4' -> 'Alpha 4', '0.2.0-beta.1' -> 'Beta 1', '1.0.0-rc.2' ->
    'Release candidate 2'; '' for a final release."""
    m = re.search(r"-(alpha|beta|rc)\.?(\d+)?", version)
    if not m:
        return ""
    name = {"alpha": "Alpha", "beta": "Beta", "rc": "Release candidate"}[m.group(1)]
    return f"{name} {m.group(2)}" if m.group(2) else name


def banner_html(version: str, mode: str) -> str:
    label = release_label(version)
    if mode == "off" or (mode == "auto" and not label):
        return ""
    label = label or f"Version {version}"
    return ('<div class="test-banner" role="note"><div class="inner">'
            f'<strong>{html.escape(label)}: early test release.</strong> '
            'It works, but expect rough edges and changes between versions. '
            'Please try it and <a href="https://github.com/fizhoo/NEC-Workbench/issues">'
            'report what breaks</a>.</div></div>')


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--repo", required=True, type=Path)
    parser.add_argument("--version", required=True)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--site-url", default="https://necworkbench.fizhoo.com")
    parser.add_argument("--banner", choices=["auto", "on", "off"], default="auto",
                        help="test-release banner on every page: auto shows it for "
                             "alpha, beta and rc versions (default)")
    options = parser.parse_args()

    if shutil.which("pandoc") is None:
        sys.exit("pandoc is required (apt install pandoc)")
    docs_dir = options.repo / "docs"
    for name, _, _ in DOCS:
        if not (docs_dir / name).is_file():
            sys.exit(f"missing {docs_dir / name}")

    version = options.version.lstrip("v")
    tag = "v" + version
    repo_url = "https://github.com/fizhoo/NEC-Workbench"
    common = {
        "version": html.escape(version),
        "year": str(datetime.date.today().year),
        "site_url": options.site_url.rstrip("/"),
        "release_url": f"{repo_url}/releases/tag/{tag}",
        "banner": banner_html(version, options.banner),
    }
    head = read(TEMPLATES / "_head.html")
    foot = read(TEMPLATES / "_foot.html")

    out = options.out
    if out.exists():
        shutil.rmtree(out)
    (out / "docs").mkdir(parents=True)
    shutil.copytree(ASSETS, out / "assets")

    # Home page
    page_head = fill(head, {**common, "root": "", "docs_current": "",
                            "title": "NEC Workbench: free NEC antenna modeling for Windows and Linux",
                            "description": "Build, run and tune NEC antenna models on one screen. "
                                           "Free and open source, with the nec2c solver included."})
    page = read(TEMPLATES / "index.html").replace("{{head}}", page_head)
    page = page.replace("{{foot}}", fill(foot, common))
    (out / "index.html").write_text(fill(page, common), encoding="utf-8")

    # Documentation pages
    doc_template = read(TEMPLATES / "doc.html")
    for name, short, description in DOCS:
        source = docs_dir / name
        body = pandoc(source)
        body = fix_links(body, f"{repo_url}/blob/{tag}")
        # The first heading becomes the page title, with the version under it.
        match = re.search(r"<h1[^>]*>(.*?)</h1>", body, re.S)
        title = re.sub(r"<[^>]+>", "", match.group(1)).strip() if match else short
        if match:
            body = body[:match.end()] + f'\n<p class="version">For version {html.escape(version)}.</p>' + body[match.end():]

        toc_file = out / ".toc-template.html"
        toc_file.write_text(TOC_TEMPLATE, encoding="utf-8")
        toc = pandoc(source, "--standalone", "--toc", "--toc-depth=2",
                     f"--template={toc_file}")
        toc_file.unlink()
        toc = fix_links(toc, f"{repo_url}/blob/{tag}")
        if toc.strip():
            toc = toc.replace("<ul>", '<nav aria-label="On this page"><p class="toc-title">On this page</p><ul>', 1)
            toc = toc.rstrip() + "\n</nav>"

        current = ' aria-current="page"'
        nav = "\n".join(
            f'<li><a href="{other[:-3]}.html"{current if other == name else ""}>{label}</a></li>'
            for other, label, _ in DOCS)
        page_head = fill(head, {**common, "root": "../", "docs_current": ' aria-current="page"',
                                "title": f"{title} | NEC Workbench",
                                "description": description})
        page = doc_template.replace("{{head}}", page_head).replace("{{foot}}", fill(foot, common))
        page = page.replace("{{docs_nav}}", nav).replace("{{toc}}", toc).replace("{{content}}", body)
        page = page.replace("{{source_url}}", f"{repo_url}/blob/{tag}/docs/{name}")
        (out / "docs" / (name[:-3] + ".html")).write_text(page, encoding="utf-8")

    print(f"Built {out} for {version}")


if __name__ == "__main__":
    main()
