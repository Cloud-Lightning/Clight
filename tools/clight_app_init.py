#!/usr/bin/env python3
"""Create a project-owned Clight app entry layer from templates."""

from __future__ import annotations

import argparse
import re
import shutil
import sys
from pathlib import Path


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Create app/AppMain and thin platform entry files for a Clight project."
    )
    parser.add_argument(
        "--platform",
        required=True,
        choices=("esp32", "hpm", "stm32"),
        help="Target platform template to copy.",
    )
    parser.add_argument(
        "--project-root",
        default=".",
        help="Project root that owns app/ and main/. Defaults to the current directory.",
    )
    parser.add_argument(
        "--clight-root",
        default="Clight",
        help="Path from project root to Clight. Defaults to Clight.",
    )
    parser.add_argument(
        "--project-name",
        default="",
        help="CMake project name. Defaults to the project root folder name.",
    )
    parser.add_argument(
        "--force",
        action="store_true",
        help="Overwrite existing generated files.",
    )
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    clight_root = Path(__file__).resolve().parents[1]
    template_root = clight_root / "templates" / "app" / args.platform
    if not template_root.is_dir():
        print(f"error: template not found: {template_root}", file=sys.stderr)
        return 2

    project_root = Path(args.project_root).resolve()
    project_root.mkdir(parents=True, exist_ok=True)

    project_name = sanitize_project_name(args.project_name or project_root.name)
    values = {
        "PROJECT_NAME": project_name,
        "CLIGHT_DIR": to_cmake_path(args.clight_root),
    }

    written = 0
    skipped = 0
    for source in sorted(template_root.rglob("*")):
        if source.is_dir():
            continue
        relative = source.relative_to(template_root)
        destination = project_root / relative

        if destination.exists() and not args.force:
            print(f"skip existing: {destination}")
            skipped += 1
            continue

        destination.parent.mkdir(parents=True, exist_ok=True)
        text = source.read_text(encoding="utf-8")
        destination.write_text(render_template(text, values), encoding="utf-8", newline="")
        print(f"write: {destination}")
        written += 1

    print(f"Clight app layer ready: platform={args.platform} written={written} skipped={skipped}")
    return 0


def render_template(text: str, values: dict[str, str]) -> str:
    for key, value in values.items():
        text = text.replace(f"{{{{{key}}}}}", value)
    return text


def sanitize_project_name(value: str) -> str:
    sanitized = re.sub(r"[^A-Za-z0-9_]", "_", value)
    if not sanitized:
        return "clight_app"
    if not re.match(r"^[A-Za-z_]", sanitized):
        return f"clight_{sanitized}"
    return sanitized


def to_cmake_path(value: str) -> str:
    return value.replace("\\", "/")


if __name__ == "__main__":
    raise SystemExit(main())
