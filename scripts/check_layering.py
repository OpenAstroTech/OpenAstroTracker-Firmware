#!/usr/bin/env python3
"""Enforce the layering rules in ARCHITECTURE.md section 5.

The layers are local PlatformIO libraries (`lib/oat-types`, `lib/oat-ports`, `lib/oat-core`,
`lib/oat-hal`, `lib/oat-adapters`), each with a `library.json` that declares the layers it may
use. PlatformIO's Library Dependency Finder resolves the graph for the build, but it resolves an
include by *searching* the ``lib`` include paths, so an undeclared cross-layer include still
compiles. This script closes that gap: every cross-layer ``#include`` must appear in the
including library's declared ``dependencies``.

`core/` is the domain and `ports/` is what it needs from the outside world. Neither may reach for
a hardware API, a platform type, or a compile-time feature switch: that is what keeps them
host-testable. `[env:native]` compiles those layers with no Arduino core in the include path, so
the vendor rules below are also a compile error there — they are repeated here because they still
catch the one thing the host build cannot see, a board-configuration `#if`.

`src/app/ui/` obeys the same rules: it is compiled by `[env:native]` and host-tested, so a menu
screen may reach hardware only through a port.

`src/app/main.cpp` is held to the strictest rule of all: **no conditional directive at all**. The
entry point is the sketch and nothing else, so it cannot drift back into a board-specific boot
sequence.

Usage:
    python scripts/check_layering.py          # exit 1 and list violations
    python scripts/check_layering.py -v       # also print the files scanned
"""

import argparse
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SUFFIXES = (".h", ".hpp", ".cpp")

LAYERS = ("types", "ports", "core", "hal", "adapters")
LAYER_DIRS = {layer: ROOT / "lib" / f"oat-{layer}" for layer in LAYERS}

# Name -> pattern. Matched against the code with comments removed, so prose that mentions
# "String" or "millis()" does not trip the check.
HARDWARE_RULES = {
    "Arduino header": re.compile(r'#\s*include\s*[<"]Arduino\.h[>"]'),
    "String type": re.compile(r'(?<![\w."/>])String\s+[A-Za-z_]'),
    "Serial": re.compile(r"(?<![\w.])Serial\s*[.(]"),
    "millis()": re.compile(r"(?<![\w.])millis\s*\(\s*\)"),
    "micros()": re.compile(r"(?<![\w.])micros\s*\(\s*\)"),
    # The legacy macro's definition lives in `ports/ILogger.hpp` next to the sink it feeds; what is
    # forbidden is a *call* to it from the domain, which is what the lookbehind excludes.
    "LOG() macro": re.compile(r"(?<!define )(?<![\w.])LOG\s*\("),
    "feature #if": re.compile(
        r"#\s*(?:if|ifdef|ifndef|elif)\b[^\n]*(?:AZ_STEPPER_TYPE|ALT_STEPPER_TYPE|FOCUS_STEPPER_TYPE"
        r"|RA_DRIVER_TYPE|DEC_DRIVER_TYPE|DISPLAY_TYPE|INFO_DISPLAY_TYPE|USE_HALL_SENSOR|USE_RA_END_SWITCH"
        r"|USE_DEC_END_SWITCH|USE_GPS|USE_GYRO_LEVEL|WIFI_ENABLED)"
    ),
}

# Directory -> the hardware rules applied to the files under it. `app/ui/` is host-tested like the
# domain, so it gets the same set.
HARDWARE_FREE_DIRS = (
    LAYER_DIRS["core"] / "src",
    LAYER_DIRS["ports"] / "src",
    ROOT / "src" / "app" / "ui",
)

# `app/` and `adapters/` may name the Arduino `String` and the `LOW`/`HIGH` vocabulary the user
# configuration is written in — that is the presentation and wire layer's text type, not a platform
# service. Everything else the platform offers (its chip headers, pin maps, buses, radio, vendor
# libraries) has to arrive through a port or a HAL capability, so these are forbidden there. The
# two Arduino headers that carry `String` are the only ones allowed.
STRING_HEADERS = {"Arduino.h", "WString.h"}
VENDOR_INCLUDE = re.compile(r'#\s*include\s*[<"]([^">]+)[">]')
VENDOR_PREFIXES = ("avr/", "esp_", "hardware/", "freertos/", "pico/", "pins_")
VENDOR_HEADERS = {
    "EEPROM.h",
    "Wire.h",
    "SPI.h",
    "SD.h",
    "SoftwareSerial.h",
    "HardwareSerial.h",
    "Stream.h",
    "Printable.h",
    "IPAddress.h",
    "U8g2lib.h",
    "SSD1306.h",
    "SSD1306Wire.h",
    "LiquidCrystal.h",
    "LiquidCrystal_I2C.h",
    "LiquidTWI2.h",
    "TMCStepper.h",
    "TinyGPSPlus.h",
    "AccelStepper.h",
}
PLATFORM_FREE_DIRS = (ROOT / "src" / "app", LAYER_DIRS["adapters"] / "src")

# Files that may contain no preprocessor conditional at all.
CONDITIONAL_FREE_FILES = (ROOT / "src" / "app" / "main.cpp",)
ANY_CONDITIONAL = re.compile(r"^\s*#\s*(?:if|ifdef|ifndef|elif)\b", re.M)

CROSS_LAYER_INCLUDE = re.compile(
    r'#\s*include\s*[<"](?:\.\./)*(%s)/[^">]*[">]' % "|".join(LAYERS)
)

# The firmware allocates nothing after boot: the object graph is built into static storage.
ALLOCATION = re.compile(r"\b(new|delete)\b")
ALLOCATION_DIRS = (ROOT / "lib", ROOT / "src")
ALLOCATION_EXCLUDED = ("src/libs/",)

# Every layer namespace lives inside `namespace oat`: the whole firmware surface is `oat::`.
ROOT_NAMESPACE = "oat"
NAMESPACE_BLOCK = re.compile(r'^namespace\s+([A-Za-z_]\w*)\s*$', re.M)
NAMESPACE_DIRS = (ROOT / "lib", ROOT / "src", ROOT / "unit_tests")


def _blank_block_comment(match: "re.Match[str]") -> str:
    """Replace a block comment with its own newlines, so line numbers stay meaningful."""
    return "\n" * match.group(0).count("\n")


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", _blank_block_comment, text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def mask_literals(text: str) -> str:
    """Blank the inside of string and character literals so braces in them do not count."""
    out = []
    index = 0
    while index < len(text):
        char = text[index]
        if char in '"\'':
            end = index + 1
            while end < len(text) and text[end] not in (char, "\n"):
                end += 2 if text[end] == "\\" else 1
            out.append(char + " " * max(0, min(end, len(text)) - index - 1) + (char if end < len(text) and text[end] == char else ""))
            index = end + 1
        else:
            out.append(char)
            index += 1
    return "".join(out)


def namespace_blocks(code: str):
    """(open_line, close_line, name) for every brace-delimited namespace block, 1-based."""
    masked = mask_literals(code)
    blocks = []
    for match in NAMESPACE_BLOCK.finditer(masked):
        brace = masked.find("{", match.end())
        if brace < 0:
            continue
        depth = 0
        index = brace
        while index < len(masked):
            if masked[index] == "{":
                depth += 1
            elif masked[index] == "}":
                depth -= 1
                if depth == 0:
                    break
            index += 1
        if depth != 0:
            continue
        blocks.append((masked.count("\n", 0, match.start()) + 1, masked.count("\n", 0, index) + 1, match.group(1)))
    return blocks


def sources(directory: pathlib.Path):
    if not directory.is_dir():
        return
    for path in sorted(directory.rglob("*")):
        if path.suffix in SUFFIXES:
            yield path


def declared_dependencies(library: str) -> set:
    manifest = LAYER_DIRS[library] / "library.json"
    if not manifest.is_file():
        raise SystemExit(f"check-layering: missing {manifest.relative_to(ROOT)}")
    return set(json.loads(manifest.read_text(encoding="utf-8")).get("dependencies", {}))


def check_graph(verbose: bool) -> int:
    """Every cross-layer include must be a declared dependency of the including library."""
    violations = 0
    scanned = 0
    for library in LAYERS:
        allowed = declared_dependencies(library) | {f"oat-{library}"}
        for path in sources(LAYER_DIRS[library]):
            scanned += 1
            code = strip_comments(path.read_text(encoding="utf-8", errors="ignore"))
            for match in CROSS_LAYER_INCLUDE.finditer(code):
                layer = match.group(1)
                if layer == library or f"oat-{layer}" in allowed:
                    continue
                line = code.count("\n", 0, match.start()) + 1
                rel = path.relative_to(ROOT)
                print(f"{rel}:{line}: undeclared layer: oat-{library} includes {layer}/ but does not declare oat-{layer}")
                violations += 1
    if verbose:
        print(f"check-layering: scanned {scanned} files in {', '.join(f'lib/oat-{l}' for l in LAYERS)}")
    return violations


def check_hardware_free(verbose: bool) -> int:
    violations = 0
    scanned = 0
    for base in HARDWARE_FREE_DIRS:
        if not base.is_dir():
            print(f"check-layering: missing {base.relative_to(ROOT)}", file=sys.stderr)
            return violations + 1
        for path in sources(base):
            scanned += 1
            code = strip_comments(path.read_text(encoding="utf-8", errors="ignore"))
            for rule, pattern in HARDWARE_RULES.items():
                for match in pattern.finditer(code):
                    line = code.count("\n", 0, match.start()) + 1
                    rel = path.relative_to(ROOT)
                    print(f"{rel}:{line}: {rule}: {match.group(0).strip()[:70]}")
                    violations += 1
    if verbose:
        print(f"check-layering: scanned {scanned} hardware-free files")
    return violations


def check_allocation(verbose: bool) -> int:
    """No `new` or `delete` in the firmware: the object graph is statically allocated."""
    violations = 0
    scanned = 0
    for root in ALLOCATION_DIRS:
        for path in sources(root):
            if any(excluded in path.as_posix() for excluded in ALLOCATION_EXCLUDED):
                continue
            scanned += 1
            code = mask_literals(strip_comments(path.read_text(encoding="utf-8", errors="ignore")))
            for match in ALLOCATION.finditer(code):
                # `= delete` is the opposite of an allocation: it deletes a *function*.
                if code[: match.start()].rstrip().endswith("="):
                    continue
                line = code.count("\n", 0, match.start()) + 1
                rel = path.relative_to(ROOT)
                print(f"{rel}:{line}: dynamic allocation: `{match.group(1)}` has no place in a firmware with static storage")
                violations += 1
    if verbose:
        print(f"check-layering: scanned {scanned} files for dynamic allocation")
    return violations


def check_namespace(verbose: bool) -> int:
    """Every layer namespace must sit inside `namespace oat`."""
    violations = 0
    scanned = 0
    for root in NAMESPACE_DIRS:
        for path in sources(root):
            if "src/libs" in path.as_posix():
                continue
            scanned += 1
            code = strip_comments(path.read_text(encoding="utf-8", errors="ignore"))
            blocks = namespace_blocks(code)
            for open_line, close_line, name in blocks:
                if name not in LAYERS and name != "meade":
                    continue
                if any(o < open_line and c > close_line and n == ROOT_NAMESPACE for o, c, n in blocks):
                    continue
                rel = path.relative_to(ROOT)
                print(f"{rel}:{open_line}: bare layer namespace: `namespace {name}` is not inside `namespace {ROOT_NAMESPACE}`")
                violations += 1
    if verbose:
        print(f"check-layering: scanned {scanned} files for namespace nesting")
    return violations


def check_vendor_isolation(verbose: bool) -> int:
    """`app/` and `adapters/` reach the platform only through a port or a HAL capability."""
    violations = 0
    scanned = 0
    for base in PLATFORM_FREE_DIRS:
        for path in sources(base):
            scanned += 1
            code = strip_comments(path.read_text(encoding="utf-8", errors="ignore"))
            for match in VENDOR_INCLUDE.finditer(code):
                header = match.group(1)
                basename = header.rsplit("/", 1)[-1]
                if basename in STRING_HEADERS:
                    continue
                if not (header in VENDOR_HEADERS or header.startswith(VENDOR_PREFIXES)):
                    continue
                line = code.count("\n", 0, match.start()) + 1
                rel = path.relative_to(ROOT)
                print(f"{rel}:{line}: vendor header: `{header}` belongs behind a port or in hal/")
                violations += 1
    if verbose:
        print(f"check-layering: scanned {scanned} app/adapters files for vendor headers")
    return violations


def check_entry_point(verbose: bool) -> int:
    violations = 0
    for path in CONDITIONAL_FREE_FILES:
        if not path.is_file():
            print(f"check-layering: missing {path.relative_to(ROOT)}", file=sys.stderr)
            return violations + 1
        code = strip_comments(path.read_text(encoding="utf-8", errors="ignore"))
        for match in ANY_CONDITIONAL.finditer(code):
            line = code.count("\n", 0, match.start()) + 1
            rel = path.relative_to(ROOT)
            print(f"{rel}:{line}: conditional directive: the entry point carries none ({match.group(0).strip()})")
            violations += 1
    if verbose:
        print(f"check-layering: scanned {len(CONDITIONAL_FREE_FILES)} entry point(s)")
    return violations


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-v", "--verbose", action="store_true", help="report what was scanned")
    args = parser.parse_args()

    violations = (
        check_graph(args.verbose)
        + check_namespace(args.verbose)
        + check_allocation(args.verbose)
        + check_vendor_isolation(args.verbose)
        + check_hardware_free(args.verbose)
        + check_entry_point(args.verbose)
    )
    if violations:
        print(f"\ncheck-layering: {violations} violation(s)", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
