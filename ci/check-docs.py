#!/usr/bin/env python3
"""Check standalone documentation inventory and local Markdown file links."""

from pathlib import Path
import re
import sys
from urllib.parse import unquote, urlsplit


def main() -> int:
    root = Path(__file__).resolve().parent.parent
    required = (
        "README.md", "LICENSE", "THIRD_PARTY_NOTICES.md", "CONTRIBUTING.md",
        "SECURITY.md", "CHANGELOG.md", "docs/README.md", "docs/development.md",
        "docs/user-guide.md", "docs/testing.md", "docs/architecture.md",
        "docs/api-contracts.md", "docs/data-formats.md", "docs/acceptance.md",
        "docs/repository.md", "docs/releasing.md",
    )
    errors = [f"Missing required document: {name}" for name in required
              if not (root / name).is_file()]
    documents = sorted(root.glob("*.md")) + sorted((root / "docs").rglob("*.md"))
    for document in documents:
        text = document.read_text(encoding="utf-8")
        for match in re.finditer(r"\[[^\]\n]*\]\(([^)\n]+)\)", text):
            destination = match.group(1).strip().strip("<>")
            url = urlsplit(destination)
            if url.scheme or url.netloc or not url.path:
                continue
            target = (document.parent / unquote(url.path)).resolve()
            label = document.relative_to(root).as_posix()
            if not target.is_relative_to(root):
                errors.append(f"{label}: link escapes standalone repository: {destination}")
            elif not target.exists():
                errors.append(f"{label}: missing local link target: {destination}")
    if errors:
        print("\n".join(errors), file=sys.stderr)
        return 1
    print(f"Documentation inventory and local file links passed ({len(documents)} Markdown files).")
    print("This does not check external URLs, anchors, compilation or runtime behavior.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
