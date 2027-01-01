#!/usr/bin/env python3
"""Keeps docs/context/ true: one file for each module, with its sources, functions, readings and usual faults.

check-context.py                 check everything; called by check-notes.sh
check-context.py stamp FILE...   these files were read and are true; also writes docs/context/by-source.md anew

"## Sources" lists what a file is about:
  `app/history.cpp`: job           the whole file
  `core/metrics.def#cpu`: job      only the lines whose id begins with "cpu."
  `app/qml/Hardware.qml#cpu`: job  only the entries named cpu
  `core/metrics.def#rest`: job     what no other context file claims
  `app/glyphs/`: job               a folder: which files there are, not what is in them
A context file is STALE when its sources changed after it was stamped.
"""
import hashlib
import re
import subprocess
import sys
from functools import cache
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CONTEXT = "docs/context/"
INDEX, BY_SOURCE = CONTEXT + "README.md", CONTEXT + "by-source.md"
MOST_LINES = 150
HEADINGS = ("What it does", "Sources", "If something is wrong")
# Where text files may be. One text serves people and every AI tool, so files for one tool have no place here.
TEXT_FILES = re.compile(r"(README|AGENTS|CONTRIBUTING|SECURITY|CHANGELOG)\.md|(.+/)?AGENTS\.md|(docs|\.github)/.+\.md")
HIDDEN = re.compile(r"\.(github/.+|gitignore|gitattributes|editorconfig|clang-format)")
NO_CONTEXT = re.compile(r"LICENSE|\.gitignore|docs/.+|(.+/)?CMakeLists\.txt|.+\.md")   # besides those a file names anyway
CODE_ENDINGS = r"cpp|h|qml|py|sh|in|def|txt|cmake|yml|html|md"
faults = []


def bad(text):
    """Remembers one fault; the check goes on and fails at the end."""
    faults.append(text)


@cache
def repo_files():
    """Every file of the repository that exists, also new ones that are not committed yet. Sorted: Git lists those first, and a
    stamp must not change when they are committed."""
    listed = subprocess.run(["git", "-C", ROOT, "ls-files", "-co", "--exclude-standard"], capture_output=True, text=True, check=True).stdout
    return sorted(name for name in listed.split("\n") if name and (ROOT / name).is_file())


@cache
def text_of(name):
    """The text of a file of the repository; pictures and files that do not exist give nothing."""
    if name not in repo_files():
        return ""
    try:
        return (ROOT / name).read_text(encoding="utf-8")
    except UnicodeDecodeError:
        return ""


@cache
def context_files():
    """The files written by hand, without the list this program makes."""
    return [name for name in repo_files() if name.startswith(CONTEXT) and name.endswith(".md") and name != BY_SOURCE]


def section(name, heading):
    """The lines of one "## heading" of a context file."""
    found = re.search(rf"^## {re.escape(heading)}\n(.*?)(?=^## |^Verified: |\Z)", text_of(name), re.M | re.S)
    return found.group(1) if found else ""


@cache
def sources_of(name):
    """The sources a context file lists, as they are written there."""
    out = []
    for names in re.findall(r"^- ((?:`[^`]+`(?:, )?)+):", section(name, "Sources"), re.M):
        out += re.findall(r"`([^`]+)`", names)
    return out


@cache
def keys_of(path):
    """The names after "#" that context files use for a source."""
    listed = {source for name in context_files() for source in sources_of(name)}
    return sorted(source.split("#")[1] for source in listed if source.startswith(path + "#") and not source.endswith("#rest"))


def entry(path, key):
    """The lines of a source that belong to a key, as line numbers."""
    lines = text_of(path).split("\n")
    if path.endswith(".def"):
        return [at for at, line in enumerate(lines) if f'"{key}.' in line]
    out = []
    for at, line in enumerate(lines):
        if not re.match(rf"        {re.escape(key)}: \{{", line):
            continue
        depth = 0
        for end in range(at, len(lines)):
            out.append(end)
            depth += lines[end].count("{") - lines[end].count("}")
            if depth <= 0:
                break
    return out


def content(source):
    """What a source stands for, as text; None when it does not exist."""
    path, _, key = source.partition("#")
    if path.endswith("/"):
        inside = [name for name in repo_files() if name.startswith(path)]
        return "\n".join(inside) if inside else None
    if path not in repo_files():
        return None
    if key == "":
        data = (ROOT / path).read_bytes()
        return data.hex()
    lines = text_of(path).split("\n")
    if key == "rest":
        taken = {at for other in keys_of(path) for at in entry(path, other)}
        return "\n".join(line for at, line in enumerate(lines) if at not in taken)
    return "\n".join(lines[at] for at in entry(path, key)) or None


def stamp_of(name):
    """A short number made from everything a context file is about."""
    digest = hashlib.sha256()
    for source in sorted(sources_of(name)):
        digest.update(f"{source}\n{content(source)}\n".encode())
    return digest.hexdigest()[:12]


@cache
def words():
    """Every word of the program and its tests, to find names that do not exist (any more)."""
    out = set()
    for name in repo_files():
        if not name.endswith((".md", ".html")):
            out.update(re.findall(r"\w+", text_of(name)))
    return out


@cache
def program():
    """All text of the program in one piece."""
    return "\n".join(text_of(name) for name in repo_files() if not name.endswith((".md", ".html")))


@cache
def readings():
    """The ids of core/metrics.def."""
    return set(re.findall(r'^ARGUSSWEEP_METRIC\(\w+, "([^"]+)"', text_of("core/metrics.def"), re.M))


def check_names(name):
    """Functions, files and readings that a context file names have to exist."""
    text = text_of(name)
    quoted = re.findall(r"`([^`\n]+)`", re.sub(r"```.*?```", "", text, flags=re.S))
    stacks = re.findall(r"```\n(.*?)```", text, re.S)
    calls = [call for piece in quoted for call in re.findall(r"([A-Za-z_][\w:.]*)\(", piece) if "/" not in piece]
    calls += [call for stack in stacks for call in re.findall(r"\b([A-Z]\w+::\w+)", stack)]
    for call in calls:
        for word in re.split(r"::|\.", call):
            if word and word not in words():
                bad(f"{name}: `{call}()`: there is no '{word}' in the program")
    program_named = ""
    for piece in re.findall(r"`(\w+(?:\(\))?)`", section(name, "Tests")):
        if not piece.endswith("()"):
            program_named = piece
        elif not re.search(rf"\b{piece[:-2]}\(", text_of(f"tests/{program_named}.cpp")):
            bad(f"{name}: there is no test `{piece}` in tests/{program_named}.cpp")
    endings = {file.split("/")[-1] for file in repo_files()}
    for piece in quoted + [word for stack in stacks for word in stack.split()]:
        if not re.fullmatch(rf"[\w.\-/]*[\w\-]\.({CODE_ENDINGS})", piece) or piece.startswith("/") or re.match(r"[A-Z]+([A-Z][a-z]\w*)?\.", piece):
            continue
        known = piece in repo_files() or CONTEXT + piece in repo_files() or ("/" not in piece and piece in endings) or piece in program()
        if not known:
            bad(f"{name}: there is no file `{piece}`")
    areas = {identifier.split(".")[0] for identifier in readings()}
    for piece in quoted:
        if not re.fullmatch(r"[a-z\-]+(\.\w+)+(\.\*)?", piece) or piece.split(".")[0] not in areas or re.search(rf"\.({CODE_ENDINGS})$", piece):
            continue
        known = any(identifier.startswith(piece[:-1]) for identifier in readings()) if piece.endswith(".*") else piece in readings() or piece in program()
        if not known:
            bad(f"{name}: there is no reading `{piece}` in core/metrics.def")


def check_file(name):
    """The form of one context file, and whether its sources are still those it was written for."""
    text = text_of(name)
    if text.count("\n") > MOST_LINES:
        bad(f"{name}: {text.count(chr(10))} lines (limit {MOST_LINES}): divide it by module")
    check_names(name)
    if name == INDEX:
        return
    for heading in HEADINGS:
        if not section(name, heading).strip():
            bad(f"{name}: '## {heading}' is missing or empty")
    for source in sources_of(name):
        if content(source) is None:
            bad(f"{name}: source `{source}` does not exist")
    if f"`{name.removeprefix(CONTEXT)}`" not in text_of(INDEX):
        bad(f"{INDEX} does not list `{name.removeprefix(CONTEXT)}`")
    stamped = re.search(r"^Verified: (\w+)$", text, re.M)
    if not stamped or stamped.group(1) != stamp_of(name):
        bad(f"STALE {name}: its sources changed. Read it and 'git diff', correct it, then scripts/check-notes.sh stamp {name}")


def check_coverage():
    """Every source file, every reading and every hardware page is explained somewhere."""
    listed = {source for name in context_files() for source in sources_of(name)}
    folders = tuple(source for source in listed if source.endswith("/"))
    for name in repo_files():
        if not (name in listed or name + "#rest" in listed or name.startswith(folders) or NO_CONTEXT.fullmatch(name)):
            bad(f"{name} is in no context file: add it to the Sources of a file in {CONTEXT} and explain it there")
    everything = "\n".join(text_of(name) for name in context_files())
    named = set(re.findall(r"`([a-z\-]+\.[\w.*]+)`", everything))
    groups = tuple(piece[:-1] for piece in named if piece.endswith(".*"))
    for identifier in sorted(readings()):
        if identifier not in named and not identifier.startswith(groups):
            bad(f"the reading `{identifier}` is explained in no context file")
    pages = re.search(r"readonly property var pages: \(\{(.*?)^    \}\)", text_of("app/qml/Hardware.qml"), re.M | re.S)
    for page in re.findall(r"^        (\w+): \{", pages.group(1) if pages else "", re.M):
        if f"app/qml/Hardware.qml#{page}" not in listed:
            bad(f"the page '{page}' of app/qml/Hardware.qml is explained in no context file")


def check_places():
    """Notes stand where every person and every tool finds them."""
    for name in repo_files():
        if name.endswith(".md") and not TEXT_FILES.fullmatch(name):
            bad(f"{name}: notes go in AGENTS.md or docs/, one text for everyone")
        if name.startswith(".") and not HIDDEN.fullmatch(name):
            bad(f"{name}: no files for a single tool or editor")


def by_source():
    """The list "source file: context file", made from all "Sources"."""
    places = {}
    for name in context_files():
        for source in sources_of(name):
            path, _, key = source.partition("#")
            places.setdefault(re.sub(r"\.(cpp|h)$", "", path), {}).setdefault(name.removeprefix(CONTEXT), set()).add(key)
    lines = ["# Which context file explains a source file", "",
             "Made by `scripts/check-notes.sh stamp`; do not edit. `NAME` stands for NAME.cpp and NAME.h.", ""]
    folder = ""
    for path in sorted(places, key=lambda path: (str(Path(path).parent), path)):
        if str(Path(path).parent) != folder:
            folder = str(Path(path).parent)
            lines += ["", f"## {'the main folder' if folder == '.' else folder}"] if lines[-1] else [f"## {'the main folder' if folder == '.' else folder}"]
        parts = []
        for name, keys in sorted(places[path].items()):
            keys = sorted(keys - {"", "rest"})
            parts.append(f"`{name}`" + (f" ({', '.join(keys)})" if keys else ""))
        lines.append(f"- `{path}`: {', '.join(parts)}")
    return "\n".join(lines) + "\n"


def stamp(names):
    """Marks context files as read and true, and writes the list of sources anew."""
    for name in names:
        name = str(Path(name).resolve().relative_to(ROOT)) if Path(name).is_absolute() else name
        if name not in context_files() or name == INDEX:
            print(f"{name} is no context file", file=sys.stderr)
            return 1
        text = re.sub(r"\n*(^Verified: .*\n?)*\Z", "\n", text_of(name), flags=re.M)
        (ROOT / name).write_text(f"{text}\nVerified: {stamp_of(name)}\n", encoding="utf-8")
    (ROOT / BY_SOURCE).write_text(by_source(), encoding="utf-8")
    return 0


def main():
    """Checks everything, or stamps; ends with 1 when something is wrong."""
    if sys.argv[1:2] == ["stamp"]:
        return stamp(sys.argv[2:])
    if INDEX not in repo_files():
        bad(f"{INDEX} is missing")
    for name in context_files():
        check_file(name)
    check_coverage()
    check_places()
    if (text_of(BY_SOURCE) if BY_SOURCE in repo_files() else "") != by_source():
        bad(f"STALE {BY_SOURCE}: scripts/check-notes.sh stamp")
    for fault in faults:
        print("FAIL", fault)
    if not faults:
        print(f"context: ok, {len(context_files())} files")
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main())
