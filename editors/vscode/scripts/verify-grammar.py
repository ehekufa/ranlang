#!/usr/bin/env python3
"""Validate the Ran VS Code extension manifests, grammar, snippets, and theme."""

from __future__ import annotations

import json
import re
import sys
from pathlib import Path
from typing import Any


EXT_DIR = Path(__file__).resolve().parent.parent
REPO_ROOT = EXT_DIR.parent.parent


def load_json(path: Path) -> Any:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except Exception as exc:
        raise AssertionError(f"Invalid JSON in {path}: {exc}") from exc


def collect_regexes(node: Any, location: str, out: list[tuple[str, str]]) -> None:
    if isinstance(node, dict):
        for key in ("match", "begin", "end", "while"):
            if key in node:
                value = node[key]
                assert isinstance(value, str), f"{location}.{key} must be a string"
                out.append((f"{location}.{key}", value))
        for key, value in node.items():
            collect_regexes(value, f"{location}.{key}", out)
    elif isinstance(node, list):
        for idx, item in enumerate(node):
            collect_regexes(item, f"{location}[{idx}]", out)


def collect_includes(node: Any, out: list[str]) -> None:
    if isinstance(node, dict):
        if "include" in node and isinstance(node["include"], str):
            out.append(node["include"])
        for value in node.values():
            collect_includes(value, out)
    elif isinstance(node, list):
        for item in node:
            collect_includes(item, out)


def check_captures(node: Any, location: str) -> None:
    if isinstance(node, dict):
        for pattern_key, cap_key in (
            ("match", "captures"),
            ("begin", "beginCaptures"),
            ("end", "endCaptures"),
        ):
            if pattern_key in node and cap_key in node:
                compiled = re.compile(node[pattern_key])
                for group_id in node[cap_key].keys():
                    idx = int(group_id)
                    assert idx <= compiled.groups, (
                        f"{location}.{cap_key}[{group_id}] exceeds capture group count "
                        f"({compiled.groups}) for pattern {node[pattern_key]!r}"
                    )
        for key, value in node.items():
            check_captures(value, f"{location}.{key}")
    elif isinstance(node, list):
        for idx, item in enumerate(node):
            check_captures(item, f"{location}[{idx}]")


def extract_scopes(grammar: dict[str, Any], line: str) -> list[tuple[str, str]]:
    """Lightweight single-line TextMate matcher for regression verification."""
    repo = grammar["repository"]
    rules: list[dict[str, Any]] = []

    def expand(patterns: list[dict[str, Any]]) -> None:
        for pat in patterns:
            if "include" in pat:
                ref = pat["include"]
                if ref.startswith("#"):
                    expand(repo[ref[1:]]["patterns"])
            else:
                rules.append(pat)

    expand(grammar["patterns"])

    tokens: list[tuple[str, str]] = []
    pos = 0
    length = len(line)
    while pos < length:
        best_start = length + 1
        best_match: re.Match[str] | None = None
        best_rule: dict[str, Any] | None = None

        for rule in rules:
            regex_str = rule.get("match") or rule.get("begin")
            if not regex_str:
                continue
            m = re.compile(regex_str).search(line, pos)
            if m is None:
                continue
            abs_start = m.start()
            if abs_start < best_start:
                best_start = abs_start
                best_match = m
                best_rule = rule
                if best_start == pos:
                    break

        if best_match is None or best_rule is None:
            break

        if "begin" in best_rule and "end" in best_rule:
            end_re = re.compile(best_rule["end"])
            after_begin = best_start + (best_match.end() - best_match.start())
            end_m = end_re.search(line, after_begin)
            end_pos = end_m.end() if end_m else length
            span_text = line[best_start:end_pos]
            if "name" in best_rule:
                tokens.append((best_rule["name"], span_text))
            for sub in best_rule.get("patterns", []):
                if "match" in sub and "name" in sub:
                    for sub_m in re.finditer(sub["match"], line[after_begin : end_m.start() if end_m else length]):
                        tokens.append((sub["name"], sub_m.group(0)))
            pos = max(end_pos, pos + 1)
            continue

        if "captures" in best_rule:
            for gid, cap_info in best_rule["captures"].items():
                idx = int(gid)
                text = best_match.group(idx)
                if text is not None and "name" in cap_info:
                    tokens.append((cap_info["name"], text))
                if text is not None and "patterns" in cap_info:
                    for sub_pat in cap_info["patterns"]:
                        if "include" in sub_pat and sub_pat["include"].startswith("#"):
                            for sub in repo[sub_pat["include"][1:]]["patterns"]:
                                if "match" in sub and "name" in sub:
                                    for sub_m in re.finditer(sub["match"], text):
                                        tokens.append((sub["name"], sub_m.group(0)))
        if "name" in best_rule:
            tokens.append((best_rule["name"], best_match.group(0)))

        advance = best_start + max(1, best_match.end() - best_match.start())
        pos = advance

    return tokens


def main() -> int:
    pkg = load_json(EXT_DIR / "package.json")
    lang_cfg = load_json(EXT_DIR / "language-configuration.json")
    grammar = load_json(EXT_DIR / "syntaxes" / "ran.tmLanguage.json")
    snippets = load_json(EXT_DIR / "snippets" / "ran.code-snippets")
    theme = load_json(EXT_DIR / "themes" / "ran-sea-color-theme.json")

    # 1. Verify package.json structure and all referenced files.
    for field in ("name", "displayName", "version", "publisher", "license", "icon", "contributes"):
        assert pkg.get(field), f"Missing required package.json field: {field}"
    assert (EXT_DIR / pkg["icon"]).is_file(), f"Missing icon file: {pkg['icon']}"
    contributes = pkg["contributes"]
    languages = contributes["languages"]
    assert any(lang["id"] == "ran" and ".rn" in lang["extensions"] and {".rh", ".rnc"} <= set(lang["extensions"]) for lang in languages)
    for lang in languages:
        assert (EXT_DIR / lang["configuration"]).is_file(), f"Missing config: {lang['configuration']}"
    for gram in contributes["grammars"]:
        assert (EXT_DIR / gram["path"]).is_file(), f"Missing grammar: {gram['path']}"
        assert gram["scopeName"] == grammar["scopeName"]
    for snip in contributes["snippets"]:
        assert (EXT_DIR / snip["path"]).is_file(), f"Missing snippets: {snip['path']}"
    for th in contributes["themes"]:
        assert (EXT_DIR / th["path"]).is_file(), f"Missing theme: {th['path']}"

    # 2. Validate language-configuration regexes.
    for key in ("wordPattern",):
        re.compile(lang_cfg[key])
    for key in ("increaseIndentPattern", "decreaseIndentPattern"):
        re.compile(lang_cfg["indentationRules"][key])
    for key in ("start", "end"):
        re.compile(lang_cfg["folding"]["markers"][key])
    for rule in lang_cfg.get("onEnterRules", []):
        re.compile(rule["beforeText"])

    # 3. Validate grammar regexes, includes, and capture group indices.
    regexes: list[tuple[str, str]] = []
    collect_regexes(grammar, "grammar", regexes)
    assert len(regexes) >= 20, "Grammar seems unexpectedly small"
    for loc, pattern in regexes:
        try:
            re.compile(pattern)
        except re.error as exc:
            raise AssertionError(f"Invalid regex at {loc}: {pattern!r} -> {exc}") from exc

    includes: list[str] = []
    collect_includes(grammar, includes)
    repo_keys = set(grammar.get("repository", {}).keys())
    for inc in includes:
        if inc.startswith("#"):
            target = inc[1:]
            assert target in repo_keys, f"Unresolved grammar include: {inc}"

    check_captures(grammar, "grammar")

    # 4. Validate snippets.
    assert len(snippets) >= 15, "Expected a rich set of Ran snippets"
    seen_prefixes: set[str] = set()
    for name, entry in snippets.items():
        prefix = entry.get("prefix")
        body = entry.get("body")
        desc = entry.get("description")
        assert isinstance(prefix, str) and prefix.strip(), f"Snippet {name!r} has invalid prefix"
        assert prefix not in seen_prefixes, f"Duplicate snippet prefix: {prefix!r}"
        seen_prefixes.add(prefix)
        assert isinstance(body, list) and body and all(isinstance(line, str) for line in body), (
            f"Snippet {name!r} has invalid body"
        )
        assert isinstance(desc, str) and desc.strip(), f"Snippet {name!r} missing description"

    # 5. Validate theme structure.
    assert theme.get("name") and theme.get("type") == "dark"
    assert isinstance(theme.get("colors"), dict) and theme["colors"]
    assert isinstance(theme.get("tokenColors"), list) and theme["tokenColors"]

    # 6. Tokenize real Ran files across the repository and assert key scopes appear.
    sample_files = sorted(
        list(REPO_ROOT.glob("*.rn"))
        + list((REPO_ROOT / "examples").glob("*.rn"))
        + list((REPO_ROOT / "test").glob("*.rn"))
        + list((REPO_ROOT / "include").glob("*.rh"))
        + list((REPO_ROOT / "examples").rglob("*.rnc"))
    )
    assert sample_files, "No .rn/.rh files found to test grammar against"

    found_scopes: set[str] = set()
    found_pairs: set[tuple[str, str]] = set()
    for file_path in sample_files:
        for line in file_path.read_text(encoding="utf-8").splitlines():
            for scope, text in extract_scopes(grammar, line):
                found_scopes.add(scope)
                found_pairs.add((scope, text))

    # Also test synthetic edge cases (escape sequences, doc comments, hex, floats).
    edge_lines = [
        '/// TODO: verify Ran lexer escapes',
        'let msg = "line1\\nline2\\t\\"ok\\"\\\\";',
        'let bad = "\\q";',
        'let sci = 2.5E-1;',
        'let hex_col = 0x38bdf8;',
        'match val { Dir::North | Dir::South => 1, _ => 0 }',
        'unsafe extern "C" from "ran_physics" { fn f(s: *const u8) -> i64; }',
    ]
    for line in edge_lines:
        for scope, text in extract_scopes(grammar, line):
            found_scopes.add(scope)
            found_pairs.add((scope, text))

    required_pairs = [
        ("comment.line.double-slash.ran",),
        ("comment.line.documentation.ran",),
        ("storage.type.class.todo.ran", "TODO"),
        ("constant.character.escape.ran", "\\n"),
        ("invalid.illegal.escape.ran", "\\q"),
        ("keyword.control.import.ran", "import"),
        ("storage.modifier.unsafe.ran", "unsafe"),
        ("storage.modifier.extern.ran", "extern"),
        ("storage.type.function.ran", "fn"),
        ("entity.name.function.ran", "fib"),
        ("storage.type.struct.ran", "struct"),
        ("entity.name.type.struct.ran", "Box2"),
        ("storage.type.class.ran", "class"),
        ("entity.name.type.class.ran", "Vec2"),
        ("entity.name.function.ran", "length_squared"),
        ("storage.type.enum.ran", "enum"),
        ("entity.name.type.enum.ran", "Dir"),
        ("constant.other.enum.ran", "North"),
        ("keyword.control.ran", "match"),
        ("keyword.control.ran", "defer"),
        ("keyword.control.ran", "spawn"),
        ("support.type.primitive.ran", "i64"),
        ("support.type.primitive.ran", "f64"),
        ("support.type.primitive.ran", "bool"),
        ("support.type.primitive.ran", "u8"),
        ("support.function.builtin.ran", "print"),
        ("support.function.builtin.ran", "alloc_array"),
        ("support.function.builtin.ran", "free"),
        ("support.function.builtin.ran", "scene3d"),
        ("support.function.builtin.ran", "box3d"),
        ("constant.numeric.hex.ran", "0x38bdf8"),
        ("constant.numeric.float.ran", "2.5E-1"),
        ("constant.language.boolean.ran", "true"),
        ("variable.language.wildcard.ran", "_"),
        ("variable.other.property.ran", "origin"),
        ("keyword.operator.arrow.ran", "=>"),
        ("keyword.operator.arrow.ran", "->"),
    ]

    for requirement in required_pairs:
        if len(requirement) == 1:
            assert requirement[0] in found_scopes, f"Expected scope not produced: {requirement[0]}"
        else:
            assert requirement in found_pairs, f"Expected (scope, token) not produced: {requirement}"

    print(
        f"OK: validated {len(regexes)} grammar regexes, {len(snippets)} snippets, "
        f"{len(sample_files)} Ran source/header files, and {len(found_scopes)} distinct scopes."
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
