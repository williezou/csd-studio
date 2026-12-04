#!/usr/bin/env python3
"""Generate GitHub Release notes from CHANGELOG.md or git commits since the previous tag."""

import argparse
import os
import re
import subprocess
import sys


def run_git(*args: str) -> str:
    result = subprocess.run(
        ["git", *args],
        capture_output=True,
        text=True,
        check=False,
    )
    if result.returncode != 0:
        return ""
    return result.stdout.strip()


def extract_from_changelog(changelog_path: str, tag: str) -> str:
    if not os.path.isfile(changelog_path):
        return ""
    version = tag[1:] if tag.startswith("v") else tag
    with open(changelog_path, "r", encoding="utf-8") as f:
        lines = f.readlines()

    header_re = re.compile(
        rf"^##\s+\[?v?{re.escape(version)}\]?(?:\s|$|[-–—(])"
    )
    in_section = False
    collected = []
    for line in lines:
        if re.match(r"^##\s+", line):
            if in_section:
                break
            if header_re.match(line):
                in_section = True
                continue
        elif in_section:
            collected.append(line)

    return "".join(collected).strip()


def find_previous_tag(tag: str) -> str:
    prev = run_git("describe", "--tags", "--abbrev=0", "--match", "v*", f"{tag}^")
    if prev:
        return prev
    tags = [t for t in run_git("tag", "--list", "v*", "--sort=-v:refname").splitlines() if t and t != tag]
    return tags[0] if tags else ""


VERSION_BUMP_RE = re.compile(
    r"^chore\s*[:：]\s*(版本号更新为|版本\s*\d|bump\s+version|release\s+v?\d)",
    re.IGNORECASE,
)
PREFIX_RE = re.compile(r"^([a-zA-Z]+)(?:\([^)]*\))?\s*[:：]\s*(.+)$")


def build_notes_from_git(tag: str, prev_tag: str, repo: str) -> str:
    rev_range = f"{prev_tag}..{tag}" if prev_tag else tag
    raw = run_git("log", "--no-merges", "--pretty=format:%h\t%s", rev_range)
    commits = []
    for line in raw.splitlines():
        if "\t" not in line:
            continue
        sha, subject = line.split("\t", 1)
        subject = subject.strip()
        if not subject:
            continue
        commits.append((sha, subject))

    filtered = [(sha, s) for sha, s in commits if not VERSION_BUMP_RE.match(s)]
    if not filtered:
        filtered = commits

    feats = []
    fixes = []
    others = []

    for sha, subject in filtered:
        m = PREFIX_RE.match(subject)
        if m:
            kind = m.group(1).lower()
            text = m.group(2).strip()
            entry = f"- {text} (`{sha}`)"
            if kind == "feat":
                feats.append(entry)
            elif kind == "fix":
                fixes.append(entry)
            else:
                others.append(f"- {subject} (`{sha}`)")
        else:
            others.append(f"- {subject} (`{sha}`)")

    sections = []
    if feats:
        sections.append("### 新功能\n" + "\n".join(feats))
    if fixes:
        sections.append("### 问题修复\n" + "\n".join(fixes))
    if others:
        sections.append("### 其他变更\n" + "\n".join(others))

    body = "\n\n".join(sections) if sections else "本次版本更新。"
    if prev_tag and repo:
        body += f"\n\n**Full Changelog**: https://github.com/{repo}/compare/{prev_tag}...{tag}"
    return body + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate release notes for a tag.")
    parser.add_argument("--tag", required=True, help="Release tag (e.g. v1.6.10)")
    parser.add_argument("--repo", default=os.environ.get("GH_REPO", ""), help="GitHub repo (owner/name)")
    parser.add_argument("--changelog", default="CHANGELOG.md", help="Optional CHANGELOG.md path")
    parser.add_argument("--output", default="", help="Write notes to file instead of stdout")
    args = parser.parse_args()

    prev_tag = find_previous_tag(args.tag)
    notes = extract_from_changelog(args.changelog, args.tag)
    if notes:
        if prev_tag and args.repo and "Full Changelog" not in notes:
            notes += f"\n\n**Full Changelog**: https://github.com/{args.repo}/compare/{prev_tag}...{args.tag}"
        notes += "\n"
    else:
        notes = build_notes_from_git(args.tag, prev_tag, args.repo)

    if args.output:
        with open(args.output, "w", encoding="utf-8") as f:
            f.write(notes)
    else:
        sys.stdout.write(notes)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
