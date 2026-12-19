#!/usr/bin/env python3
"""Check the web site: are all links valid, and are the translations up to date?

Usage, from anywhere inside a checkout of the branch gh-pages:

    python3 _tools/check_website.py [--report FILE]

The links are those of the pages that are online, not those of the files in the
checkout. The program prints what it does. It ends with exit code 0 if all is well,
and with exit code 1 if there are problems; it then also writes them to FILE, in
Markdown. Once a week, .github/workflows/website.yml in the branch main runs it.

A translation is outdated if its English original was changed by a commit that came
after the last commit that changed the translation. If a change does not concern the
translations, such as the correction of a typo, write "[translations ok]" into the
commit message, and the commit is ignored here.
"""

import argparse
import collections
import concurrent.futures
import html.parser
import json
import os
import pathlib
import re
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.parse
import urllib.request

SITE = "https://akaflieg-freiburg.github.io/enroute/"
MANUAL = "https://akaflieg-freiburg.github.io/enrouteManual/"

# Waiting times, in seconds, before a failed request is tried again
RETRY_AFTER = (10, 30, 120)

# Answers of servers that do not like automatic requests. They say nothing about the link.
REFUSALS = (401, 403, 429)

IGNORE_MARKER = "[translations ok]"


# --- Web pages ---------------------------------------------------------------------

class Page(html.parser.HTMLParser):
    """Links and anchors of a web page"""

    def __init__(self, text):
        super().__init__()
        self.links = set()
        self.anchors = set()
        self.feed(text)

    def handle_starttag(self, tag, attrs):
        attrs = {name: value or "" for name, value in attrs}
        self.anchors.add(attrs.get("id", ""))
        if tag == "a":
            self.anchors.add(attrs.get("name", ""))
        if tag == "link" and attrs.get("rel") in ("preconnect", "dns-prefetch"):
            return
        for name in ("href", "src"):
            if name in attrs:
                self.links.add(attrs[name].strip())
        if "srcset" in attrs:
            self.links.update(part.split()[0] for part in attrs["srcset"].split(",") if part.strip())
        self.links.update(re.findall(r"url\(['\"]?([^'\")]+)", attrs.get("style", "")))


class Answer:
    """What the server says about an address"""

    def __init__(self, error=None, refused=False, text=""):
        self.error = error      # Why the address is broken, or None
        self.refused = refused  # The server refuses to tell
        self.text = text


class Web:
    """Fetches every address once, and no more than two at a time from each server"""

    def __init__(self):
        self.answers = {}
        self.slots = collections.defaultdict(lambda: threading.Semaphore(2))

    def get_all(self, urls):
        urls = sorted(set(urls) - set(self.answers))
        with concurrent.futures.ThreadPoolExecutor(16) as pool:
            self.answers.update(zip(urls, pool.map(self._get, urls)))

    def _get(self, url):
        with self.slots[urllib.parse.urlsplit(url).netloc]:
            for wait in (*RETRY_AFTER, None):
                answer, final = self._try(url)
                if final or wait is None:
                    break
                time.sleep(wait)
        if answer.refused:
            answer = self._ask_apple(url) or answer
        return answer

    @staticmethod
    def _try(url):
        """Returns the answer, and whether it is pointless to try again"""
        address = urllib.parse.quote(url, safe="/:?&=#%+,;@!$'()*~[]")
        request = urllib.request.Request(address, headers={"User-Agent": "Mozilla/5.0 (compatible; link check)"})
        try:
            with urllib.request.urlopen(request, timeout=30) as response:
                own = url.startswith((SITE, MANUAL)) and response.headers.get_content_type() == "text/html"
                return Answer(text=response.read().decode("utf-8", "replace") if own else ""), True
        except urllib.error.HTTPError as error:
            if error.code in REFUSALS:
                return Answer(refused=True), False
            return Answer(error=f"HTTP error {error.code}"), error.code in (404, 410)
        except Exception as error:  # No such server, invalid certificate, timeout, …
            return Answer(error=str(getattr(error, "reason", error)) or type(error).__name__), False

    @staticmethod
    def _ask_apple(url):
        """Apple's store pages often refuse automatic requests, but there is an interface to look up apps"""
        match = re.match(r"https://apps\.apple\.com/.*/id(\d+)", url)
        if not match:
            return None
        try:
            with urllib.request.urlopen(f"https://itunes.apple.com/lookup?id={match[1]}", timeout=30) as response:
                return Answer() if json.load(response)["resultCount"] else Answer(error="not in the App Store")
        except Exception:
            return None


def check_links(pages):
    """Returns a list of problems"""
    web = Web()
    page_urls = [SITE + page for page in pages]
    web.get_all(page_urls)

    used_on = collections.defaultdict(set)
    for page_url in page_urls:
        used_on[page_url].add(page_url)
        for link in Page(web.answers[page_url].text).links:
            target = urllib.parse.urljoin(page_url, link)
            if target.startswith(("http://", "https://")):
                used_on[target].add(page_url)
    web.get_all(urllib.parse.urldefrag(target).url for target in used_on)

    anchors = {}
    broken = []
    refused = set()
    for target, users in sorted(used_on.items()):
        url, anchor = urllib.parse.urldefrag(target)
        answer = web.answers[url]
        error = answer.error
        if answer.refused:
            refused.add(url)
        if not error and anchor and answer.text:
            if url not in anchors:
                anchors[url] = find_anchors(url, answer.text)
            if urllib.parse.unquote(anchor) not in anchors[url] and anchor != "top":
                error = f"the page has no anchor “{anchor}”"
        if error:
            where = ", ".join("/" + user.removeprefix(SITE) for user in sorted(users))
            broken.append(f"{target} – {error}. Used on: {where}")

    print(f"Checked {len(used_on)} links on {len(pages)} pages, {len(broken)} broken")
    for url in sorted(refused):
        print(f"  Not checked, the server refuses automatic requests: {url}")
    return broken


def find_anchors(url, text):
    if url == MANUAL + "forward.html":
        # This page finds the right chapter of the manual with the help of a table
        match = re.search(r"anchorMap\s*=\s*(\{.*?\})", text, re.DOTALL)
        return set(json.loads(match[1])) if match else set()
    return Page(text).anchors


# --- Files -------------------------------------------------------------------------

def git(*args):
    return subprocess.run(("git", *args), check=True, capture_output=True, text=True).stdout.strip()


def read_pages(root):
    """Returns the addresses of all pages, relative to SITE"""
    result = [""]
    for file in sorted((root / "_pages").rglob("*.markdown")):
        match = re.search(r"^permalink:\s*/(\S*)", file.read_text(encoding="utf-8"), re.MULTILINE)
        if not match:
            sys.exit(f"{file} has no permalink")
        result.append(match[1])
    return result


def check_translations(root):
    """Returns a list of problems"""
    if git("rev-parse", "--is-shallow-repository") == "true":
        sys.exit("The translations can only be checked if the checkout contains the whole history")

    languages = re.findall(r"^- code:\s*(\w+)", (root / "_data/languages.yml").read_text(encoding="utf-8"), re.MULTILINE)
    languages.remove("en")
    originals = {"index.markdown": "_pages/home/{}.markdown"}
    for file in sorted((root / "_pages").glob("*.markdown")):
        originals[f"_pages/{file.name}"] = f"_pages/{{}}/{file.name}"
    if not languages or len(originals) < 2:
        sys.exit("Did not find the languages and the pages of the web site")

    problems = []
    for original, pattern in originals.items():
        for language in languages:
            translation = pattern.format(language)
            last = git("log", "-1", "--format=%H", "--", translation)
            if not last or not (root / translation).exists():
                problems.append(f"`{translation}` is missing")
                continue
            newer = git("log", "--reverse", "--format=%h %cs %s", "--fixed-strings", "--invert-grep",
                        f"--grep={IGNORE_MARKER}", f"{last}..HEAD", "--", original)
            if newer:
                problems.append(f"`{translation}` is older than `{original}`, which was changed by: "
                                + "; ".join(newer.splitlines()))
    print(f"Checked {len(originals) * len(languages)} translations, {len(problems)} missing or outdated")
    return problems


# --- Main --------------------------------------------------------------------------

def main():
    parser = argparse.ArgumentParser(description="Check links and translations of the web site")
    parser.add_argument("--report", type=pathlib.Path, help="write the problems to this file, if there are any")
    report = parser.parse_args().report
    if report:
        report = report.absolute()

    root = pathlib.Path(__file__).resolve().parent.parent
    os.chdir(root)

    text = ""
    for title, problems in (("Missing or outdated translations", check_translations(root)),
                            ("Broken links", check_links(read_pages(root)))):
        if problems:
            text += f"### {title}\n\n" + "".join(f"- {problem}\n" for problem in problems) + "\n"
    if not text:
        print("All is well")
        return 0
    print("\n" + text)
    if report:
        report.write_text(text, encoding="utf-8")
    return 1


if __name__ == "__main__":
    sys.exit(main())
