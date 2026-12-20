"""Mirror arithmetic tracker entries into GitHub Issues by permanent ID."""
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ENTRY = re.compile(r"([A-Z]+[0-9]+)  (.+)")
MARKER = re.compile(r"^<!-- arithmetic:([A-Z]+[0-9]+) -->")


def entries(path):
    lines = path.read_text().splitlines()
    seen = set()
    deferred = False
    for index, line in enumerate(lines):
        if line.startswith("Deferred "):
            deferred = True
        if path.name == "TODO":
            if not line.startswith("[ ]"):
                continue
            line = line.removeprefix("[ ] ")
        elif not re.match(r"^(?:[A-Z]+[0-9]|\* )", line):
            continue
        match = ENTRY.fullmatch(line)
        if not match or match[1] in seen:
            raise ValueError(f"{path}:{index + 1} needs a unique ID and two spaces")
        key, title = match.groups()
        seen.add(key)
        body = [title]
        for continuation in lines[index + 1:]:
            if not continuation.startswith(" "):
                break
            body.append(continuation.strip())
        section = path.name + (" (deferred)" if deferred else "")
        yield key, title, "### " + section + "\n\n" + "\n\n".join([body[0], " ".join(body[1:])]).rstrip()


def desired():
    issues = {}
    for file in ("BUGS", "TODO"):
        for key, title, section in entries(ROOT / file):
            if key not in issues:
                issues[key] = {"title": f"[{key}] {title}",
                               "body": f"<!-- arithmetic:{key} -->\nManaged from main. Edit the tracker files to change this description."}
            issues[key]["body"] += "\n\n" + section
    return issues


def api(endpoint, payload=None, method=None):
    command = ["gh", "api", endpoint]
    if payload is None:
        command += ["--paginate", "--slurp"]
    else:
        command += ["--method", method, "--input", "-"]
    return json.loads(subprocess.check_output(command, text=True,
                      input=json.dumps(payload) if payload else None))


def sync(repo, wanted):
    endpoint = f"repos/{repo}/issues"
    existing = {}
    for page in api(endpoint + "?state=all&per_page=100"):
        for issue in page:
            if "pull_request" in issue or issue["user"]["login"] != "github-actions[bot]":
                continue
            match = MARKER.match(issue["body"] or "")
            if match:
                if match[1] in existing:
                    raise ValueError(f"Multiple issues for {match[1]}")
                existing[match[1]] = issue

    for key, fields in wanted.items():
        issue = existing.get(key)
        if not issue:
            print("Creating", key)
            api(endpoint, fields, "POST")
        elif issue["state"] != "open" or any(issue[k] != v for k, v in fields.items()):
            print("Updating", key)
            api(f"{endpoint}/{issue['number']}", dict(fields, state="open"), "PATCH")
        else:
            continue
        time.sleep(1)


if __name__ == "__main__":
    if sys.argv[1:] == ["--sync"]:
        sync(os.environ["GITHUB_REPOSITORY"], desired())
    elif len(sys.argv) == 1:
        print(json.dumps(desired(), indent=2))
    else:
        sys.exit("Usage: issues.py [--sync]")
