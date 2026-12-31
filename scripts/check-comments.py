#!/usr/bin/env python3
"""Every function says what it does: lists those without a description.

check-comments.py [FILE...]     without files: all C++, QML and shell files and Python scripts of the repository

A description is a comment on the line above, or at the end of the line. Not asked for:
  - a function in a .cpp file whose header describes it; `override`: the interface describes it
  - what a Q_PROPERTY names as its READ, WRITE or NOTIFY: the property is the description
  - constructors, destructors, operators and functions that are `= default` or `= delete`
  - signals such as nameChanged(): there is nothing more to say
  - the makeXCollector() functions: core/collectors/hardware.def is the list that describes them
  - one line that only hands out or takes over a value, such as `int count() const { return m_count; }`
  - test functions (their names are the description), main(), and handlers such as onClicked in QML
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
KEYWORDS = {"if", "for", "while", "switch", "return", "catch", "sizeof", "else", "do", "requires", "static_assert", "co_await", "alignas", "decltype", "defined", "new", "delete", "throw", "emit", "connect"}
# A type, a name and an opening bracket, at the start of a line. Not a call, an assignment or a macro.
CPP = re.compile(r"^(?P<indent>\s*)(?P<type>(?:\[\[[^\]]*\]\]\s*)?(?:[\w:<>,*&\s\[\]]|\.\.\.)*?[\w>*&\]]\s*[\s*&])(?P<name>~?[A-Za-z_]\w*(?:::~?\w+)*)\s*\((?P<rest>.*)$")
QML = re.compile(r"^\s*function\s+(?P<name>\w+)\s*\((?P<rest>.*)$")
SHELL = re.compile(r"^(?P<name>[A-Za-z_]\w*)\s*\(\)\s*\{(?P<rest>.*)$")
PYTHON = re.compile(r"^\s*def\s+(?P<name>\w+)\s*\((?P<rest>.*)$")


def described(lines, at, mark):
    """True when a comment stands above line `at`, or at the end of it. Skips attributes and templates between them."""
    if mark in re.sub(r'"[^"]*"', '""', lines[at]):
        return True
    above = at - 1
    while above >= 0 and re.match(r"\s*(template\b|Q_INVOKABLE\s*$|\[\[.*\]\]\s*$|requires\b)", lines[above]):
        above -= 1
    return above >= 0 and bool(re.match(rf"\s*({re.escape(mark)}|/?\*)", lines[above]))


def header_of(path):
    """The names in the header beside a .cpp file, or in the one header its folder shares, such as collectors.h."""
    names = set()
    headers = [path.with_suffix(".h")] + sorted(path.parent.glob("*.h")) if path.suffix == ".cpp" else []
    for header in headers:
        if header.is_file():
            names.update(re.findall(r"\b(\w+)\s*\(", header.read_text(encoding="utf-8")))
    return names


def cpp(path, lines):
    """Undescribed functions of a C++ file as (line number, name)."""
    elsewhere = header_of(path)
    accessors = {word for line in lines if "Q_PROPERTY" in line for word in re.findall(r"\b(?:READ|WRITE|NOTIFY)\s+(\w+)", line)}
    for number, line in enumerate(lines):
        code = re.sub(r'"(?:[^"\\]|\\.)*"', '""', line).split("//")[0]
        found = CPP.match(code)
        if not found or code.lstrip().startswith(("#", "Q_PROPERTY", "Q_ENUM", "Q_CLASSINFO", "Q_EMIT", "using", "friend", "return", "else", "case", "constexpr auto", "ARGUSSWEEP_")):
            continue
        name, kind, rest = found["name"], found["type"].strip(), found["rest"]
        first = kind.split()[0] if kind.split() else ""
        if name in KEYWORDS or first in KEYWORDS or "operator" in kind or "=" in kind:
            continue
        # Inside a function there are calls and variables, not functions. Namespaces and classes do not indent the
        # code of a namespace here, so indentation tells the two apart.
        if path.suffix == ".cpp" and found["indent"]:
            continue
        if path.suffix == ".h" and found["indent"] and in_function(lines, number):
            continue
        if path.suffix == ".h" and len(found["indent"]) > 4 and not in_nested_class(lines, number):
            continue
        if name == "operator" or first == "explicit" or re.fullmatch(r"make\w*Collector", name):
            continue
        if name.lower().endswith("changed") and before_section(lines, number).startswith("Q_SIGNALS"):
            continue
        if "::" in name or name in elsewhere or name in accessors:   # described there
            continue
        whole = code + "".join(lines[number + 1:number + 3]) if ";" not in code and "{" not in code else code
        if re.search(r"\boverride\b|\bfinal\b|=\s*(default|delete)", whole.split(";")[0]):
            continue
        if re.search(r"\{\s*(return\s+(\*|&)?(int|qsizetype|bool)?\(?[\w.>\-\*()]+\)?|[\w.>\-]+\s*=\s*[\w:()]+)\s*;\s*\}\s*$", code) and "," not in code.split("{")[-1]:
            continue
        if name == "main" or "Q_SLOTS" in before_section(lines, number) or path.name.startswith(("test_", "app_clicks")) and "::" not in name and found["indent"]:
            continue
        if rest.strip().startswith(("*", "&")) or not described(lines, number, "//"):
            yield number + 1, name


def in_function(lines, number):
    """True when a line of a header is inside the body of a function that starts at the left edge."""
    for above in range(number - 1, -1, -1):
        if re.match(r"^\S", lines[above]) and not re.match(r"^(public|private|protected|Q_SIGNALS|#)", lines[above]):
            return lines[above].startswith("{")
    return False


def in_nested_class(lines, number):
    """True when a line of a header with 8 spaces belongs to a struct inside a class."""
    for above in range(number - 1, max(number - 60, -1), -1):
        if re.match(r"^    (struct|class)\b.*\{\s*$", lines[above]):
            return True
        if re.match(r"^    \S", lines[above]) and not re.match(r"^    [}\w:]*;?$", lines[above]):
            return False
    return False


def before_section(lines, number):
    """The last access word (public:, Q_SIGNALS:, private Q_SLOTS: ...) above a line."""
    for above in range(number - 1, -1, -1):
        if re.match(r"^\s*(public|private|protected|Q_SIGNALS)\b.*:\s*$", lines[above]):
            return lines[above]
        if re.match(r"^(class|struct)\b", lines[above]):
            return ""
    return ""


def simple(pattern, mark):
    """A finder for languages where one pattern is enough."""
    def find(_, lines):
        """Undescribed functions as (line number, name)."""
        for number, line in enumerate(lines):
            found = pattern.match(line)
            if not found or re.match(r"on[A-Z]", found["name"]):
                continue
            if mark == '"""' and number + 1 < len(lines) and any(mark in below for below in lines[number + 1:number + 4]):
                continue
            if not described(lines, number, "#" if mark == '"""' else mark):
                yield number + 1, found["name"]
    return find


FINDERS = {".h": cpp, ".cpp": cpp, ".qml": simple(QML, "//"), ".sh": simple(SHELL, "#"), ".py": simple(PYTHON, '"""')}


def main():
    """Prints one line for each undescribed function; ends with 1 when there is any."""
    names = sys.argv[1:] or subprocess.run(["git", "-C", ROOT, "ls-files", "-co", "--exclude-standard"], capture_output=True, text=True, check=True).stdout.split("\n")
    missing = 0
    for name in names:
        path = ROOT / name
        if path.suffix not in FINDERS or not path.is_file():
            continue
        for line, function in FINDERS[path.suffix](path, path.read_text(encoding="utf-8").split("\n")):
            print(f"{name}:{line}: {function}: say what it does")
            missing += 1
    if missing == 0:
        print("comments: ok")
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
