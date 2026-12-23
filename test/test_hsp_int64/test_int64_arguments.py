"""Run with: python3 test/test_hsp_int64/test_int64_arguments.py"""

import os
from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
HSPCMP = Path(os.environ.get("HSPCMP", str(ROOT / "hspcmp"))).resolve()
HSP3CL = Path(os.environ.get("HSP3CL", str(ROOT / "hsp3cl"))).resolve()


class Int64ArgumentsTest(unittest.TestCase):
    def run_hsp(self, body, expected=None, error=None):
        with tempfile.TemporaryDirectory(prefix="hsp-int64-") as directory:
            source = Path(directory) / "test.hsp"
            output = source.with_suffix(".ax")
            source.write_text('#include "hsp3cl.as"\n' + body + "\nend\n")
            compiled = subprocess.run(
                [str(HSPCMP), "-d", "-i", "-u",
                 "--compath=" + str(ROOT / "common") + "/",
                 str(source), "-o" + str(output)],
                cwd=directory, capture_output=True, text=True, timeout=10,
            )
            self.assertEqual(compiled.returncode, 0, compiled.stdout + compiled.stderr)
            self.assertTrue(output.exists(), compiled.stdout)
            result = subprocess.run(
                [str(HSP3CL), str(output)],
                cwd=directory, capture_output=True, text=True, timeout=5,
            )
            # The legacy GPIO backend reports initialization without hardware.
            stdout = result.stdout.removeprefix("gpiod initalize failed.\n")
            if error is not None:
                self.assertNotEqual(result.returncode, 0, stdout)
                self.assertRegex(stdout, r"#Error " + str(error) + r"(?:\s|$)")
            else:
                self.assertEqual(result.returncode, 0, stdout + result.stderr)
                self.assertEqual(stdout, expected)

    def test_integer_writes(self):
        for suffix in ("", "L"):
            with self.subTest(suffix=suffix):
                self.run_hsp(f"""
sdim buf,16
value = 305419896{suffix}
poke buf,0,value
wpoke buf,2,value
lpoke buf,4,value
mes peek(buf,0)
mes wpeek(buf,2)
mes lpeek(buf,4)
mes peek(buf,1)
mes peek(buf,8)
""", "120\n22136\n305419896\n0\n0\n")

    def test_wide_writes_keep_low_bits(self):
        self.run_hsp("""
sdim buf,16
value = 1311768467463790320L
poke buf,0,value
wpoke buf,2,value
lpoke buf,4,value
mes peek(buf,0)
mes wpeek(buf,2)
mes lpeek(buf,4)
mes peek(buf,8)
value = -1L
poke buf,0,value
wpoke buf,2,value
lpoke buf,4,value
mes peek(buf,0)
mes wpeek(buf,2)
mes lpeek(buf,4)
""", "240\n57072\n-1698898192\n0\n255\n65535\n-1\n")

    def test_write_defaults_and_strings(self):
        self.run_hsp("""
sdim buf,16
poke buf,0,"AB"
mes strsize
mes buf
poke buf,0
wpoke buf,2
lpoke buf,4
mes peek(buf,0)
mes wpeek(buf,2)
mes lpeek(buf,4)
""", "2\nAB\n0\n0\n0\n")

    def test_writes_still_reject_other_types_and_overflow(self):
        for command in ("poke", "wpoke", "lpoke"):
            with self.subTest(command=command, value="1.0"):
                self.run_hsp(f"sdim buf,8\n{command} buf,0,1.0", error=6)
            with self.subTest(command=command, overflow=True):
                self.run_hsp(f"dim buf,2\n{command} buf,8,1L", error=20)
        for command in ("wpoke", "lpoke"):
            with self.subTest(command=command, string=True):
                self.run_hsp(f'sdim buf,8\n{command} buf,0,"1"', error=6)

    def test_for_loops(self):
        cases = (
            ("0", "3", "1", "0\n1\n2\n"),
            ("0L", "3L", "1L", "0\n1\n2\n"),
            ("3L", "0L", "-1L", "3\n2\n1\n"),
            ("2147483646L", "2147483649L", "1", "2147483646\n2147483647\n2147483648\n"),
            ("-2147483647L", "-2147483650L", "-1", "-2147483647\n-2147483648\n-2147483649\n"),
            ("0", "3L", "1", "0\n1\n2\n"),
            ("0L", "3", "1", "0\n1\n2\n"),
            ("3L", "3L", "1", ""),
            ("0L", "3L", "4294967296L", "0\n"),
            ("3L", "0L", "-4294967296L", "3\n"),
        )
        for start, limit, step, expected in cases:
            with self.subTest(start=start, limit=limit, step=step):
                self.run_hsp(
                    f"for value,{start},{limit},{step}\nmes str(value)\nnext", expected,
                )

    def test_exgoto_mixed_comparisons(self):
        cases = (
            ("0", "1", "4294967296L", False),
            ("0", "-1", "-4294967296L", False),
            ("4294967296L", "1", "1", True),
            ("-4294967296L", "-1", "-1", True),
            ("42L", "0.5", "42.9", True),
            ('int64("9223372036854775807")', "1", 'int64("9223372036854775806")', True),
            ('int64("-9223372036854775808")', "-1", 'int64("-9223372036854775807")', True),
        )
        for value, direction, limit, taken in cases:
            with self.subTest(value=value, limit=limit):
                self.run_hsp(f"""
value = {value}
exgoto value,{direction},{limit},*taken
mes "fallthrough"
goto *done
*taken
mes "taken"
*done
""", "taken\n" if taken else "fallthrough\n")

    def test_exgoto_still_rejects_noninteger_variables(self):
        for value in ('"1"', "1.0"):
            with self.subTest(value=value):
                self.run_hsp(f"value={value}\nexgoto value,1,2,*done\n*done", error=6)

    def test_exgoto_reads_target_before_evaluating_limits(self):
        self.run_hsp("""
goto *main
#defcfunc retype_target
    value = "changed"
    return 10L
#defcfunc resize_array
    arr(1024) = 1
    return 10L
*main
value = 42L
exgoto value, 1, retype_target(), *taken1
mes "fallthrough1"
goto *next1
*taken1
mes "taken1"
*next1
dim arr, 2
arr(0) = 42
exgoto arr(0), 1, resize_array(), *taken2
mes "fallthrough2"
goto *done
*taken2
mes "taken2"
*done
""", "taken1\ntaken2\n")

    def test_conditions_keep_all_integer_bits(self):
        for value, truth in (("0L", False), ("1L", True), ("-1L", True),
                             ("4294967296L", True), ("-4294967296L", True),
                             ("0.5", False), ("1.5", True)):
            with self.subTest(value=value):
                self.run_hsp(f"""
if {value} {{
    mes "true"
}} else {{
    mes "false"
}}
""", "true\n" if truth else "false\n")
        self.run_hsp('if "1" : mes "unexpected"', error=6)

    def test_assert_keeps_all_integer_bits(self):
        for value, passes in (("0L", False), ("1L", True), ("-1L", True),
                              ("4294967296L", True), ("-4294967296L", True),
                              ("0.5", False), ("1.5", True)):
            with self.subTest(value=value):
                self.run_hsp(f'assert {value}\nmes "passed"', "passed\n" if passes else "")
        self.run_hsp('assert "1"', error=6)

    def test_on_branch_keeps_all_integer_bits(self):
        for value, expected in (
            ("0L", "l0\n"),
            ("1L", "l1\n"),
            ("-1L", "fallthrough\n"),
            ("2L", "fallthrough\n"),
            ("4294967296L", "fallthrough\n"),
            ("4294967297L", "fallthrough\n"),
        ):
            with self.subTest(kind="goto", value=value):
                self.run_hsp(f"""
on {value} goto *l0, *l1
mes "fallthrough"
goto *done
*l0
mes "l0"
goto *done
*l1
mes "l1"
*done
""", expected)
            with self.subTest(kind="gosub", value=value):
                self.run_hsp(f"""
on {value} gosub *s0, *s1
mes "after"
goto *done
*s0
mes "l0"
return
*s1
mes "l1"
return
*done
""", ("" if expected == "fallthrough\n" else expected) + "after\n")

    def test_array_indices(self):
        self.run_hsp("""
dim values,2,2
index64=1L
values(index64,index64)=42
mes values(index64,index64)
values(index64,2L)=43
mes values(index64,2L)
""", "42\n43\n")
        for index in ("-1L", "2147483647L", "4294967296L"):
            for access in (f"mes values({index})", f"values({index})=42"):
                with self.subTest(index=index, access=access):
                    self.run_hsp("dim values,2\n" + access, error=7)
        for index in ("1.0", '"1"'):
            with self.subTest(index=index):
                self.run_hsp(f"dim values,2\nmes values({index})", error=6)

    def test_existing_scalar_conversions(self):
        self.run_hsp("""
dim values,3L
mes length(values)
repeat 3L
    mes cnt
loop
goto *main
#deffunc accept_int int p_value
    mes p_value
    return
*main
accept_int 42L
""", "3\n0\n1\n2\n42\n")


class EmbedNumericTest(unittest.TestCase):
    def test_numeric_parameters(self):
        sources = [
            "test/test_hsp_int64/test_embed_numeric.cpp",
            "src/hsp3embed/hsp3code.cpp",
            "src/hsp3/hspvar_core.cpp",
            "src/hsp3/hspvar_int.cpp",
            "src/hsp3/hspvar_int64.cpp",
            "src/hsp3/hspvar_double.cpp",
            "src/hsp3/hspvar_str.cpp",
            "src/hsp3/strbuf.cpp",
            "src/hsp3/stack.cpp",
            "src/hsp3/linux/supio_linux.cpp",
        ]
        with tempfile.TemporaryDirectory(prefix="hsp-embed-numeric-") as directory:
            executable = Path(directory) / "test_embed_numeric"
            compiled = subprocess.run(
                ["c++", "-std=c++11", "-Wno-write-strings", "-DHSP64",
                 "-DHSPLINUX", "-DHSP_COM_UNSUPPORTED", "-UNDEBUG",
                 # Legacy embed callbacks still have 32-bit signatures.
                 "-fpermissive", "-ffunction-sections", "-fdata-sections",
                 "-Wl,--gc-sections", *sources, "-o", str(executable)],
                cwd=ROOT, capture_output=True, text=True, timeout=60,
            )
            self.assertEqual(compiled.returncode, 0, compiled.stdout + compiled.stderr)
            result = subprocess.run(
                [str(executable)], capture_output=True, text=True, timeout=5,
            )
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertEqual(result.stdout, "embed numeric parameters: OK\n")


if __name__ == "__main__":
    unittest.main()
