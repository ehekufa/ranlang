"""Initialize a project manifest or verify its exact Ran SDK requirement."""

import re
import sys
from subprocess import CalledProcessError
from pathlib import Path
import tomllib


# Keep consistent with the installed SDK check in singularity.sh.
NUMBER = r"(?:0|[1-9][0-9]*)"
VERSION = re.compile(rf"{NUMBER}\.{NUMBER}\.{NUMBER}(?:-(?:alpha|beta|rc)(?:\.{NUMBER})?)?")


def main():
    command, manifest_path, sdk_version = sys.argv[1:]
    manifest = Path(manifest_path)
    if command == "init":
        name = re.sub(r"[^A-Za-z0-9_-]+", "-", manifest.parent.name).strip("-_") or "ran-project"
        with manifest.open("x", encoding="utf-8", newline="\n") as file:
            file.write(f'[package]\nname = "{name}"\nversion = "0.1.0"\nran = "{sdk_version}"\n')
        print(manifest)
        return

    with manifest.open("rb") as file:
        config = tomllib.load(file)
    package = config.get("package", {})
    if not isinstance(package, dict):
        raise ValueError("[package] must be a TOML table")
    required = package.get("ran", sdk_version)
    if not isinstance(required, str) or not VERSION.fullmatch(required):
        raise ValueError('[package].ran must be an exact version such as "1.0.0" or "1.0.1-alpha.1"')
    if required != sdk_version:
        raise ValueError(
            f"project requires Ran {required}, but this SDK is Ran {sdk_version}; "
            "run the matching SDK's bin/singularity"
        )
    if command == "fetch":
        from singularity_fetch import fetch

        fetch(manifest.parent, config, VERSION)


if __name__ == "__main__":
    try:
        main()
    except FileExistsError as error:
        sys.exit(f"Singularity: manifest already exists: {error.filename}")
    except (OSError, ValueError, CalledProcessError) as error:
        sys.exit(f"Singularity: {sys.argv[2]}: {error}")
