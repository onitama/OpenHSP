#!/usr/bin/env python3
"""Exercise installation ownership without Git, built runtimes, or root access."""

from pathlib import Path
import os
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]

with tempfile.TemporaryDirectory(prefix="openhsp-install-rules-") as directory:
    tmp = Path(directory)
    source = tmp / "source"
    source.mkdir()
    shutil.copyfile(ROOT / "makefile.install", source / "makefile.install")
    shutil.copyfile(ROOT / "hsed.desktop", source / "hsed.desktop")
    for name in ("hspcmp", "hsed", "hsed.png", "payload", "man/hspcmp.1", "man/hsed.1",
                 "sample/old.hsp", "sample/space dir/space name.hsp", "sample/stray.ax"):
        path = source / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("fixture\n")
    data_list = source / "install-data.list"
    data_list.write_text("sample/old.hsp\nsample/space dir/space name.hsp\n")
    prefix = "/opt/open hsp"
    stage = tmp / "staging area"
    installed = stage / prefix.lstrip("/")
    private = installed / "lib/openhsp"

    def make(goal, *settings):
        subprocess.run([
            "make", "-s", "-f", "makefile.install", "-o", "all", goal,
            f"PREFIX={prefix}", f"DESTDIR={stage}", "TARGETS=hspcmp hsed",
            "INSTALL_DATA_FILES=payload", "HELP_INDEXES=", *settings,
        ], cwd=source, check=True)

    (source / "sample/old.hsp").chmod(0o755)
    previous_umask = os.umask(0o077)
    try:
        make("install")
    finally:
        os.umask(previous_umask)
    assert (private / "sample/old.hsp").is_file()
    assert (private / "sample/old.hsp").stat().st_mode & 0o777 == 0o644
    assert (private / "sample/space dir").stat().st_mode & 0o777 == 0o755
    assert (private / "sample/space dir/space name.hsp").stat().st_mode & 0o777 == 0o644
    assert not (private / "sample/stray.ax").exists()
    desktop = (installed / "share/applications/hsed.desktop").read_text()
    assert f'Exec="{prefix}/lib/openhsp/hsed"' in desktop
    assert f"Icon={prefix}/share/pixmaps/hsed.png" in desktop
    manifest = private / "install-manifest.txt"
    assert str(stage) not in manifest.read_text()

    # A changed checkout must not strand old files or delete new user additions.
    (source / "sample/old.hsp").unlink()
    (source / "sample/new.hsp").write_text("new source\n")
    data_list.write_text("sample/new.hsp\n")
    user_file = private / "sample/new.hsp"
    user_file.write_text("user addition\n")
    make("uninstall", "TARGETS=hspcmp", "INSTALL_DATA_FILES=", "INSTALL_DATA_LIST=missing")
    assert not (private / "sample/old.hsp").exists()
    assert user_file.read_text() == "user addition\n"
    assert not (installed / "bin/hsed").exists()
    assert not manifest.exists()
    user_file.unlink()

    # Reinstall preserves ownership of files removed from the distribution.
    make("install")
    (source / "sample/new.hsp").unlink()
    (source / "sample/latest.hsp").write_text("latest\n")
    data_list.write_text("sample/latest.hsp\n")
    make("install")
    assert (private / "sample/new.hsp").exists()
    assert f"{prefix}/lib/openhsp/sample/new.hsp" in manifest.read_text()
    assert f"{prefix}/lib/openhsp/sample/latest.hsp" in manifest.read_text()
    # Uninstall does not need any of the original data files or the source list.
    data_list.unlink()
    shutil.rmtree(source / "sample")
    make("uninstall")
    assert not any(path.is_file() or path.is_symlink() for path in stage.rglob("*"))

    # Missing ownership records must never trigger a guess based on the source.
    (private / "sample").mkdir(parents=True, exist_ok=True)
    user_file.write_text("unmanaged\n")
    make("uninstall")
    assert user_file.read_text() == "unmanaged\n"

print("Explicit data selection, staging, ownership, reinstall, and uninstall checks passed.")
