#!/usr/bin/env python3
"""Run after make: python3 test/test_install.py (uses temporary directories)."""

import argparse
import ctypes
import ctypes.util
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from urllib.parse import urlsplit


ROOT = Path(__file__).resolve().parents[1]
PROGRAMS = ("hspcmp", "hsp3cl", "hsp3dish", "hsp3gp", "hsed")
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--gpio", choices=("auto", "none", "gpiod", "sysfs"), default="auto")
GPIO = parser.parse_args().gpio


def make(*args):
    subprocess.run(["make", "-C", str(ROOT), f"GPIO={GPIO}", *args], check=True)


def output(*args, cwd):
    result = subprocess.run(
        args, cwd=cwd, env={**os.environ, "LC_ALL": "C"}, stdout=subprocess.PIPE,
    )
    assert result.returncode == 0, result.stdout
    return result.stdout


with tempfile.TemporaryDirectory(prefix="openhsp-install-test-") as tmp:
    tmp = Path(tmp)
    prefix = tmp / "prefix"
    make("install", f"PREFIX={prefix}")
    bindir = prefix / "bin"
    private = prefix / "lib/openhsp"

    for program in PROGRAMS:
        assert os.access(bindir / program, os.X_OK), program
        page = prefix / "share/man/man1" / f"{program}.1"
        assert page.is_file(), page
        if shutil.which("man"):
            assert str(page).encode() in output(
                "man", "-M", str(prefix / "share/man"), "-w", "1", program, cwd=tmp,
            )
        dependencies = subprocess.check_output(["readelf", "-d", str(private / program)])
        assert b"libgpiod" not in dependencies, dependencies
    modules = list(private.glob("libhsp3gpio_*.so"))
    if GPIO == "none":
        assert not modules
    for module in modules:
        assert not (bindir / module.name).exists(), "Providers must not get command wrappers"
    assert f'exec "{private}/hsed"' in (bindir / "hsed").read_text()
    assert f'Exec="{private}/hsed"' in (
        prefix / "share/applications/hsed.desktop"
    ).read_text()
    assert f'Icon={prefix}/share/pixmaps/hsed.png' in (
        prefix / "share/applications/hsed.desktop"
    ).read_text()
    expected_data = set((ROOT / "install-data.list").read_text().splitlines())
    expected_data.update(("hsphelp/hsphelp.idx", "hsphelp_en/hsphelp.idx"))
    for directory in ("common", "hsphelp", "hsphelp_en", "hspsdk/hsphelp", "doclib",
                      "doclib_en", "sample", "hsptv"):
        installed_data = {
            str(path.relative_to(private)) for path in (private / directory).rglob("*")
            if path.is_file()
        }
        assert installed_data == {p for p in expected_data if p.startswith(directory + "/")}

    # Offline manual entry points must retain their relative links and styling.
    for name in ("index.htm", "index_en.htm"):
        for reference in re.findall(r'(?:href|src)="([^"]+)"', (private / name).read_text()):
            link = urlsplit(reference)
            if not link.scheme and not link.netloc and link.path:
                assert (private / link.path).is_file(), (name, reference)
    assert (private / "single.css").is_file()
    assert not (private / "docs").exists()

    # Load the installed GUI font using SDL_ttf without requiring a display.
    ttf = ctypes.CDLL(ctypes.util.find_library("SDL2_ttf"))
    ttf.TTF_OpenFont.argtypes = [ctypes.c_char_p, ctypes.c_int]
    ttf.TTF_OpenFont.restype = ctypes.c_void_p
    ttf.TTF_CloseFont.argtypes = [ctypes.c_void_p]
    assert ttf.TTF_Init() == 0
    try:
        font = ttf.TTF_OpenFont(os.fsencode(private / "ipaexg.ttf"), 18)
        assert font, "Installed GUI font could not be opened"
        ttf.TTF_CloseFont(font)
    finally:
        ttf.TTF_Quit()

    # Compile and execute outside the source tree, including runtime selection.
    project = tmp / "project"
    project.mkdir()
    (project / "hello.hsp").write_text(
        '#include "hsp3cl.as"\nmes "installed runtime works"\nend\n'
    )
    output(str(bindir / "hspcmp"), "-i", "-u", "hello.hsp", cwd=project)
    assert b"installed runtime works" == output(
        str(bindir / "hsp3cl"), "hello.ax", cwd=project
    ).strip()
    # -e currently returns the header lookup status (1), even on success.
    launch = subprocess.run(
        [str(bindir / "hspcmp"), "-e", "hello.ax"],
        cwd=project, stdout=subprocess.PIPE, check=False,
    )
    assert b"installed runtime works" in launch.stdout, launch.stdout
    assert b"Process end 0." in launch.stdout, launch.stdout
    assert b"mes" in output(str(bindir / "hspcmp"), "-hmes", cwd=project)
    usage = subprocess.run([str(bindir / "hspcmp")], cwd=project, stdout=subprocess.PIPE, check=False)
    assert b"usage: hspcmp" in usage.stdout, usage.stdout

    # The runtime must find shared sample assets through its installed paths.
    (project / "assets.hsp").write_text(
        '#include "hsp3cl.as"\nexist dir_exe + "/ipaexg.ttf"\nmes strsize\n'
        'exist dir_tv + "explos.wav"\nmes strsize\nend\n'
    )
    output(str(bindir / "hspcmp"), "-i", "-u", "assets.hsp", cwd=project)
    asset_sizes = output(str(bindir / "hsp3cl"), "assets.ax", cwd=project).splitlines()
    assert list(map(int, asset_sizes)) == [
        (ROOT / "ipaexg.ttf").stat().st_size,
        (ROOT / "hsptv/explos.wav").stat().st_size,
    ]

    # A copied HGIMG4 project must retain its configuration and shader/model data.
    sample = tmp / "hgimg4-samples"
    shutil.copytree(private / "sample/hgimg4", sample)
    for name in ("hsp3dish.ini", "res/font.gpb", "res/duck.material", "res/shaders/textured.vert"):
        assert (sample / name).is_file(), name
    output(str(bindir / "hspcmp"), "-i", "-u", "test1.hsp", cwd=sample)
    assert (sample / "test1.ax").is_file()

    (project / "gpio.hsp").write_text(
        '#include "hsp3cl.as"\ndevcontrol "gpio", 5, 1\nmes stat\n'
        'devinfo message, "error"\nmes message\nend\n'
    )
    output(str(bindir / "hspcmp"), "-i", "-u", "gpio.hsp", cwd=project)
    failed_gpio = subprocess.check_output(
        [str(bindir / "hsp3cl"), "gpio.ax"], cwd=project,
        env={**os.environ, "OPENHSP_GPIO_PROVIDER": str(tmp / "missing-provider.so")},
    )
    assert failed_gpio.startswith(b"-1\n"), failed_gpio
    assert b"missing-provider.so" in failed_gpio, failed_gpio

    # F1's helper must work in an installation that the user cannot write to.
    indexes = [private / lang / "hsphelp.idx" for lang in ("hsphelp", "hsphelp_en")]
    before = [index.read_bytes() for index in indexes]
    assert all(before)
    private.chmod(0o555)
    for directory in (private / "hsphelp", private / "hsphelp_en"):
        directory.chmod(0o555)
        for file in directory.iterdir():
            file.chmod(0o444)
    try:
        # The editor runs this compiler from its installation directory.
        output(
            str(private / "hspcmp"), "-i", "-u", str(project / "hello.hsp"),
            cwd=private,
        )
        helptext = output(
            str(bindir / "hsp3cl"), str(private / "helpmes.ax"), "mes", cwd=project
        )
        assert b"[ERROR]" not in helptext and b"mes" in helptext, helptext
        # Unknown keywords (any word under the editor cursor) must not rebuild the index.
        missing = output(
            str(bindir / "hsp3cl"), str(private / "helpmes.ax"), "nosuchkeyword_xyz", cwd=project
        )
        assert b"No answer" in missing, missing
        assert before == [index.read_bytes() for index in indexes]
    finally:
        private.chmod(0o755)
        for directory in (private / "hsphelp", private / "hsphelp_en"):
            directory.chmod(0o755)

    # DESTDIR affects only where files are copied, never embedded runtime paths.
    stage = tmp / "staging area"
    make("install", "PREFIX=/usr", "MANDIR=/opt/openhsp-man", f"DESTDIR={stage}")
    staged = stage / "usr"
    for program in PROGRAMS:
        assert (stage / "opt/openhsp-man/man1" / f"{program}.1").is_file()
    assert str(stage) not in (staged / "bin/hspcmp").read_text()
    assert 'exec "/usr/lib/openhsp/hsed"' in (staged / "bin/hsed").read_text()
    assert 'Exec="/usr/lib/openhsp/hsed"' in (
        staged / "share/applications/hsed.desktop"
    ).read_text()
    assert 'Icon=/usr/share/pixmaps/hsed.png' in (
        staged / "share/applications/hsed.desktop"
    ).read_text()
    assert str(stage) not in (staged / "lib/openhsp/install-manifest.txt").read_text()
    # Cleanup also works after changing the build configuration.
    make("uninstall", "GPIO=none", "PREFIX=/usr", "MANDIR=/opt/openhsp-man", f"DESTDIR={stage}")
    assert not any(path.is_file() or path.is_symlink() for path in stage.rglob("*"))

    # Uninstall must preserve user modules and leave no installed executables.
    user_module = private / "common/user.as"
    user_module.write_text("; user module\n")
    user_sample = private / "sample/hgimg4/user.hsp"
    user_sample.write_text("; user sample\n")
    make("uninstall", f"PREFIX={prefix}")
    assert user_module.read_text() == "; user module\n"
    assert user_sample.read_text() == "; user sample\n"
    assert not any((prefix / "share/man").rglob("*.1"))
    assert not any((bindir / name).exists() or (bindir / name).is_symlink() for name in PROGRAMS)
    assert {path for path in private.rglob("*") if path.is_file()} == {user_module, user_sample}

print("Installation, command execution, help, staging, and uninstall checks passed.")
