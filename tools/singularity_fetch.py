"""Fetch pinned, source-only Ran dependencies without executing package code."""

import hashlib
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import tempfile
import tomllib


COMPONENT = re.compile(r"[A-Za-z0-9_-]+(?:\.[A-Za-z0-9_-]+)*")
ALIAS = re.compile(r"[a-z][a-z0-9_-]{0,47}")
GITHUB = re.compile(r"https://github\.com/[A-Za-z0-9-]+/[A-Za-z0-9_.-]+")
COMMIT = re.compile(r"[0-9a-f]{40}")
DIGEST = re.compile(r"[0-9a-f]{64}")
SOURCE_SUFFIXES = {".rn", ".rnc", ".rh"}
RESERVED = {"con", "prn", "aux", "nul", *(f"{prefix}{n}" for prefix in ("com", "lpt") for n in range(1, 10))}


def portable(part):
    return COMPONENT.fullmatch(part) and part.split(".")[0].lower() not in RESERVED


def dependencies(config, version_pattern):
    raw = config.get("dependencies", {})
    if not isinstance(raw, dict):
        raise ValueError("[dependencies] must be a TOML table")
    result = {}
    for alias, spec in sorted(raw.items()):
        if not ALIAS.fullmatch(alias) or not portable(alias):
            raise ValueError(f"invalid dependency alias: {alias!r}")
        if not isinstance(spec, dict) or set(spec) != {"git", "version"}:
            raise ValueError(f"{alias}: expected git and version")
        url, version = spec["git"], spec["version"]
        if not isinstance(url, str) or not GITHUB.fullmatch(url) or url.rsplit("/", 1)[-1] in {".", ".."}:
            raise ValueError(f"{alias}: expected an HTTPS GitHub repository URL")
        if not isinstance(version, str) or not version_pattern.fullmatch(version.removeprefix("=")):
            raise ValueError(f'{alias}: expected an exact version such as "=0.2.0"')
        result[alias] = {"git": url, "version": version.removeprefix("=")}
    return result


def read_lock(path, specs):
    if path.is_symlink():
        raise ValueError("ran.lock must not be a symbolic link")
    if not path.exists():
        return None
    if not path.is_file():
        raise ValueError("ran.lock must be a regular file")
    with path.open("rb") as stream:
        lock = tomllib.load(stream)
    entries = lock.get("dependencies", {})
    if type(lock.get("format")) is not int or lock["format"] != 1 or not isinstance(entries, dict):
        raise ValueError("invalid ran.lock format")
    if entries.keys() != specs.keys():
        raise ValueError("ran.toml dependencies differ from ran.lock; see the dependency update instructions")
    for alias, spec in specs.items():
        entry = entries[alias]
        if not isinstance(entry, dict) or any(entry.get(k) != v for k, v in spec.items()):
            raise ValueError(f"{alias}: dependency differs from ran.lock; see the dependency update instructions")
        if not isinstance(entry.get("commit"), str) or not COMMIT.fullmatch(entry["commit"]):
            raise ValueError(f"{alias}: invalid locked commit")
        if not isinstance(entry.get("sha256"), str) or not DIGEST.fullmatch(entry["sha256"]):
            raise ValueError(f"{alias}: invalid locked source digest")
    return entries


def git(repo, *args):
    # Do not let environment variables for an enclosing Git checkout select it instead.
    env = {k: v for k, v in os.environ.items() if k not in {
        "GIT_DIR", "GIT_WORK_TREE", "GIT_COMMON_DIR", "GIT_INDEX_FILE", "GIT_OBJECT_DIRECTORY",
        "GIT_ALTERNATE_OBJECT_DIRECTORIES", "GIT_NAMESPACE",
    }}
    env["GIT_TERMINAL_PROMPT"] = "0"
    return subprocess.check_output(["git", "-C", str(repo), *args], env=env)


def raise_walk_error(error):
    raise error


def source_digest(directory):
    digest = hashlib.sha256()
    files = []
    if directory.is_symlink() or not directory.is_dir():
        raise ValueError(f"not a regular vendored directory: {directory}")
    for current, dirs, names in os.walk(directory, onerror=raise_walk_error):
        for name in dirs + names:
            path = Path(current) / name
            if path.is_symlink():
                raise ValueError(f"unexpected link in vendored sources: {path}")
        for name in names:
            files.append(Path(current) / name)
    for path in sorted(files, key=lambda p: p.relative_to(directory).as_posix()):
        if not path.is_file():
            raise ValueError(f"not a regular vendored file: {path}")
        digest.update(path.relative_to(directory).as_posix().encode("utf-8") + b"\0")
        with path.open("rb") as stream:
            digest.update(hashlib.file_digest(stream, "sha256").digest())
    return digest.hexdigest()


def download(alias, spec, locked, scratch, output):
    repo = scratch / "repo"
    repo.mkdir()
    git(repo, "init", "--quiet", "--bare", "--template=", "--object-format=sha1")
    ref = locked["commit"] if locked else f'refs/tags/v{spec["version"]}'
    git(repo, "fetch", "--quiet", "--depth=1", "--no-tags", "--no-recurse-submodules", "--", spec["git"], ref)
    commit = git(repo, "rev-parse", "FETCH_HEAD^{commit}").decode("ascii").strip()
    if not COMMIT.fullmatch(commit) or (locked and commit != locked["commit"]):
        raise ValueError(f"{alias}: fetched commit does not match the requested commit")
    output.mkdir()
    total = 0
    paths = {}
    for record in git(repo, "ls-tree", "-r", "-l", "-z", commit, "--", "src").split(b"\0"):
        if not record:
            continue
        info, name = record.split(b"\t", 1)
        path = PurePosixPath(name.decode("utf-8"))
        if path.suffix not in SOURCE_SUFFIXES:
            continue
        parts = path.parts[1:]
        mode, kind, oid, size = info.split()
        if (path.parts[0] != "src" or not parts or not all(map(portable, parts))
                or len("/".join(("vendor", alias, *parts))) > 240
                or kind != b"blob" or mode not in {b"100644", b"100755"}):
            raise ValueError(f"{alias}: unsupported dependency source path: {path}")
        total += int(size)
        if total > 262144:
            raise ValueError(f"{alias}: dependency sources exceed 256 KiB")
        for i in range(1, len(parts) + 1):
            original = parts[:i]
            folded = tuple(part.lower() for part in original)
            if paths.setdefault(folded, original) != original:
                raise ValueError(f"{alias}: case-colliding dependency source path: {path}")
        destination = output.joinpath(*parts)
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(git(repo, "cat-file", "blob", oid.decode("ascii")))
    if not (output / "lib.rnc").is_file():
        raise ValueError(f"{alias}: repository must contain src/lib.rnc")
    digest = source_digest(output)
    if locked and digest != locked["sha256"]:
        raise ValueError(f"{alias}: fetched sources differ from ran.lock")
    shutil.rmtree(repo)
    return {**spec, "commit": commit, "sha256": digest}


def fetch(project, config, version_pattern):
    specs = dependencies(config, version_pattern)
    lock_path = project / "ran.lock"
    locked = read_lock(lock_path, specs)
    if not specs:
        print("No Ran dependencies to fetch.")
        return
    vendor = project / "vendor"
    if vendor.is_symlink() or (vendor.exists() and not vendor.is_dir()):
        raise ValueError("vendor must be a regular directory")
    missing = []
    for alias in specs:
        destination = vendor / alias
        if not destination.exists() and not destination.is_symlink():
            missing.append(alias)
        elif locked is None or source_digest(destination) != locked[alias]["sha256"]:
            raise ValueError(f"{alias}: vendor directory is not the locked copy; move or remove it before fetching")
        else:
            print(f"{alias}: already installed at {locked[alias]['commit'][:12]}")
    if not missing:
        return
    if shutil.which("git") is None:
        raise ValueError("singularity fetch requires Git")
    with tempfile.TemporaryDirectory(prefix=".ran-fetch-", dir=project) as tmp:
        scratch = Path(tmp)
        packages = scratch / "packages"
        packages.mkdir()
        entries = {}
        for alias in missing:
            entries[alias] = download(alias, specs[alias], locked[alias] if locked else None, scratch, packages / alias)
        if locked is None:
            sections = ["format = 1\n"]
            for alias, entry in entries.items():
                fields = "\n".join(f'{key} = "{value}"' for key, value in entry.items())
                sections.append(f"[dependencies.{alias}]\n{fields}\n")
            new_lock = scratch / "ran.lock"
            new_lock.write_text("\n".join(sections), encoding="utf-8", newline="\n")
            # Publish the lock first so an interrupted install can be resumed by commit.
            if lock_path.exists() or lock_path.is_symlink():
                raise ValueError("ran.lock appeared during fetch; retry without another concurrent fetch")
            new_lock.replace(lock_path)
        vendor.mkdir(exist_ok=True)
        for alias in missing:
            (packages / alias).rename(vendor / alias)
            print(f"{alias}: installed at {entries[alias]['commit'][:12]}")
