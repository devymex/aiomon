"""Build a root-owned Debian archive without relying on staging filesystem modes.

DrvFs cannot reliably chmod directories. Tar metadata is explicit; no root,
temporary external directory, maintainer scripts or package installation needed.
"""
import gzip
import io
import pathlib
import sys
import tarfile


def archive(root: pathlib.Path, control: bool) -> bytes:
    output = io.BytesIO()
    with tarfile.open(fileobj=output, mode="w", format=tarfile.USTAR_FORMAT) as tar:
        for path in sorted(root.rglob("*")):
            relative = path.relative_to(root)
            if not control and relative.parts[0] == "DEBIAN":
                continue
            if path.is_symlink():
                raise ValueError("Unexpected staging symlink")
            entry = tarfile.TarInfo("./" + relative.as_posix())
            entry.uid = entry.gid = entry.mtime = 0
            entry.uname = entry.gname = "root"
            entry.mode = 0o755 if path.is_dir() or relative.parts[0:2] == ("usr", "bin") else 0o644
            if path.is_dir():
                entry.type = tarfile.DIRTYPE
                tar.addfile(entry)
            else:
                data = path.read_bytes()
                entry.size = len(data)
                tar.addfile(entry, io.BytesIO(data))
    return gzip.compress(output.getvalue(), mtime=0)


def main() -> None:
    stage, destination = map(pathlib.Path, sys.argv[1:])
    members = {"debian-binary": b"2.0\n", "control.tar.gz": archive(stage / "DEBIAN", True),
               "data.tar.gz": archive(stage, False)}
    with destination.open("xb") as package:
        package.write(b"!<arch>\n")
        for name, data in members.items():
            header = f"{name + '/':<16}{0:<12}{0:<6}{0:<6}{'100644':<8}{len(data):<10}`\n"
            package.write(header.encode("ascii"))
            package.write(data)
            if len(data) % 2:
                package.write(b"\n")


if __name__ == "__main__":
    main()
