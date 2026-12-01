#!/usr/bin/env python3
"""Keeps a draft release on GitHub with notes for the next version.

Run on every push to main (.github/workflows/notes-draft.yml). It finds the
pull requests merged since the latest release and adds a line for each to
the draft's notes, once: the words under the pull request's "What's new"
heading (see .github/pull_request_template.md), or its title if it has
none. "None" there leaves a pull request out (CI, tests, tidying).

Lines already in the draft are never touched, so the notes can be edited
by hand on GitHub: each line carries a hidden <!-- #N --> naming its pull
request, and a pull request whose mark is already there isn't added again.
To release: Releases > the draft > Edit, read the notes, check the tag,
Publish. The notes are what the game's What's new screen shows.
"""
import json
import os
import re
import subprocess
import sys

HEADER = ("<!-- Notes for the game's What's new screen, in plain words. Edit them freely:"
          " each pull request merged to main adds its line below, once. -->")
MARK = re.compile(r"<!--\s*#(\d+)\s*-->")
HEADING = re.compile(r"^#{1,6}\s*(.*?)\s*#*\s*$")
COMMENT = re.compile(r"<!--.*?-->", re.S)
NOTHING = {"none", "nothing", "n/a", "na", "no", "-", "--"}


def whats_new(body):
    """The lines under a pull request's "What's new" heading: None if it has
    no such heading (or nothing under it), [] if it says there's nothing."""
    lines, inside, found = [], False, False
    for raw in COMMENT.sub("", (body or "").replace("\r\n", "\n")).split("\n"):
        m = HEADING.match(raw.strip())
        if m:
            inside = m.group(1).lower().replace("’", "'").startswith("what's new")
            found = found or inside
            continue
        if inside and raw.strip():
            lines.append(raw.strip())
    if not found or not lines:
        return None
    if len(lines) == 1 and lines[0].lower().strip(" .!") in NOTHING:
        return []
    out = []
    for line in lines:
        bullet = re.match(r"^(?:[-*+]|\d+[.)])\s+(.*)$", line)
        if bullet:
            out.append(bullet.group(1).strip())
        elif out:
            out[-1] += " " + line  # a paragraph, or a bullet, over several lines
        else:
            out.append(line)
    return out


def lines_for(pr):
    """The draft's lines for a pull request ({number, title, body})."""
    said = whats_new(pr.get("body"))
    if said is None:
        said = [pr["title"].strip()]
    return [f"- {text} <!-- #{pr['number']} -->" for text in said if text]


def next_version(tag):
    """v0.2.0 -> v0.3.0: the tag a new draft starts with (change it before
    publishing for a bug-fix release)."""
    m = re.match(r"^v(\d+)\.(\d+)\.(\d+)$", tag or "")
    if not m:
        return "v0.1.0"
    return f"v{m.group(1)}.{int(m.group(2)) + 1}.0"


def merge(body, prs):
    """The draft's notes with a line for each pull request not yet in them."""
    body = (body or "").replace("\r\n", "\n").rstrip()
    have = set(int(n) for n in MARK.findall(body))
    if not body:
        body = HEADER
    added = []
    for pr in prs:
        if pr["number"] in have:
            continue
        added += lines_for(pr)
    if not added:
        return body + "\n"
    sep = "\n\n" if body == HEADER or not body.split("\n")[-1].startswith("- ") else "\n"
    return body + sep + "\n".join(added) + "\n"


def gh(*args, data=None):
    out = subprocess.run(["gh", "api", *args] + (["--input", "-"] if data is not None else []),
                         input=json.dumps(data) if data is not None else None,
                         capture_output=True, text=True, check=True).stdout
    return json.loads(out) if out.strip() else None


def main():
    repo = os.environ.get("GITHUB_REPOSITORY", "andymantell/cycle-trainer")
    releases = gh(f"repos/{repo}/releases?per_page=100")
    published = [r for r in releases if not r["draft"] and not r["prerelease"]]
    latest = max(published, key=lambda r: r["published_at"]) if published else None
    since = latest["published_at"] if latest else "1970-01-01T00:00:00Z"

    prs, page = [], 1
    while True:
        found = gh("-X", "GET", "search/issues", "-f",
                   f"q=repo:{repo} is:pr is:merged base:main merged:>={since}",
                   "-f", "per_page=100", "-f", f"page={page}")
        prs += found["items"]
        if len(found["items"]) < 100:
            break
        page += 1
    prs.sort(key=lambda p: p.get("closed_at") or "")
    print(f"{len(prs)} pull requests merged since {latest['tag_name'] if latest else 'the start'}")

    drafts = [r for r in releases if r["draft"]]
    if drafts:
        draft = drafts[0]
        body = merge(draft.get("body"), prs)
        if body.strip() != (draft.get("body") or "").replace("\r\n", "\n").strip():
            gh("-X", "PATCH", f"repos/{repo}/releases/{draft['id']}", data={"body": body})
            print(f"updated the draft {draft['tag_name']}")
        else:
            print(f"the draft {draft['tag_name']} has every pull request already")
    elif prs:
        tag = next_version(latest["tag_name"] if latest else "")
        gh("-X", "POST", f"repos/{repo}/releases",
           data={"tag_name": tag, "name": tag, "target_commitish": "main", "draft": True, "body": merge("", prs)})
        print(f"made a draft {tag}")


if __name__ == "__main__":
    sys.exit(main())
