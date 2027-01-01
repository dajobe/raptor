#!/usr/bin/env python3
#
# Prepare README.html for conversion to the GitHub README.md
#
# Shared by librdf, Raptor and Rasqal. Keep the three copies identical.
# Usage: fix-readme-html.py --base-url URL [--link FROM TO] ... README.html
#
# README.html is written for the website where relative links resolve
# against the project pages.  The Markdown copy is read on GitHub, so
# relative links are made absolute, the author byline heading
# becomes a paragraph and line breaks become paragraph breaks.
#
# (C) Copyright 2026 Dave Beckett
#

import argparse
import re
import sys
from urllib.parse import urljoin


def github_href(match, base_url, links):
    """Use an explicit target or resolve a relative link against the website."""
    href = match.group(1)
    if href.startswith("#") or re.match(r"[A-Za-z][A-Za-z0-9+.-]*:", href):
        return match.group(0)
    target = links.get(href)
    if target is None:
        target = urljoin(base_url, href)
    return f'href="{target}"'


def main():
    parser = argparse.ArgumentParser(description="Prepare README.html for Pandoc")
    parser.add_argument("--base-url", required=True, help="Website directory URL")
    parser.add_argument(
        "--link",
        action="append",
        nargs=2,
        metavar=("FROM", "TO"),
        default=[],
        help="Replace an exact relative href with TO (repeatable)",
    )
    parser.add_argument("readme", metavar="README.html")
    args = parser.parse_args()
    links = dict(args.link)

    try:
        with open(args.readme, encoding="utf-8") as in_f:
            document = in_f.read()
    except OSError as e:
        parser.error(str(e))

    document = re.sub(
        r'href="([^"]*)"',
        lambda match: github_href(match, args.base_url, links),
        document,
    )
    document = re.sub(
        r'<h2(?: style="text-align:center")?>(<a [^>]+>.*?</a>)</h2>',
        r"<p>\1</p>",
        document,
        count=1,
        flags=re.DOTALL,
    )
    # Pandoc versions write Markdown hard line breaks differently
    # (trailing spaces or a backslash) so use paragraphs instead.
    document = re.sub(r"<br\s*/?>", "</p>\n<p>", document)

    sys.stdout.write(document)


if __name__ == "__main__":
    main()
