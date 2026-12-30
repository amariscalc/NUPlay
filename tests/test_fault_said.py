"""The registers and callers read out of the console's report of a fault (fault_said.h)."""
import pathlib
import struct
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
MAIN = r'''
#include "fault_said.h"
int main(int c,char**v){static uint8_t b[65536];char out[2048];FILE*f=fopen(v[1],"rb");size_t n=fread(b,1,sizeof b,f);
fclose(f);printf("%d%s",nx2_fault_said(b,n,out,sizeof out),out);
if(c>2){printf("|%d",nx2_report_names(b,n,out,sizeof out));printf("%s",out);}return 0;}
'''


def name(text):
    return bytes([0xA0 | len(text)]) + text.encode()


def u64(value):
    return b"\xcf" + struct.pack(">Q", value)


def array(values):
    head = bytes([0x90 | len(values)]) if len(values) < 16 else b"\xdc" + struct.pack(">H", len(values))
    return head + b"".join(map(u64, values))


class FaultSaidTest(unittest.TestCase):
    def said(self, report, *more):
        with tempfile.TemporaryDirectory() as folder:
            base = pathlib.Path(folder)
            (base / "main.c").write_text(MAIN)
            (base / "report").write_bytes(report)
            if not getattr(FaultSaidTest, "built", None):
                FaultSaidTest.built = tempfile.mkdtemp()
                subprocess.run(["gcc", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", "-I",
                                ROOT / "third_party/nx2-flow-loader/loader/runtime", "-o", FaultSaidTest.built + "/said", base / "main.c"], check=True)
            return subprocess.run([FaultSaidTest.built + "/said", base / "report", *more], check=True, capture_output=True, text=True).stdout

    def test_only_the_fault(self):
        report = (b"\xde\x00\x05" + name("ErrorCode") + name("2168-0002") + name("SerialNumber") + name("XKW000SECRET") +
                  name("GeneralRegisterAarch64") + array(range(0x100, 0x121)) + name("StackBacktrace64") + array([0x96A8000, 0xCFDB000]) +
                  name("ProgramMappedAddr64") + u64(0x8000000))
        said = self.said(report)
        self.assertTrue(said.startswith("3\n  ProgramMappedAddr64: 8000000\n  GeneralRegisterAarch64: 100 101 "))
        self.assertIn(" 120\n  StackBacktrace64: 96a8000 cfdb000", said)
        self.assertNotIn("SECRET", said)

    def test_cut_short(self):
        whole = name("StackBacktrace64") + array([1, 2, 3])
        for size in range(len(whole)):
            self.said(whole[:size])
        self.assertEqual(self.said(b"\x81" + name("ErrorCode") + name("2168-0002")), "0")

    def test_names_without_values(self):
        report = (b"\xde\x00\x07" + name("ErrorCode") + name("2168-0001") + name("SerialNumber") + name("XKW000SECRET") + name("Flag") + b"\xc3" +
                  name("List") + b"\xdc\x00\x02" + name("SECRET1") + name("SECRET2") + name("Bin") + b"\xc4\x03abc" + name("N") + u64(5) +
                  b"\xd9\x28" + b"L" * 40 + b"\xd3" + bytes(8))
        self.assertEqual(self.said(report, "names"), "0|7 ErrorCode SerialNumber Flag List Bin N " + "L" * 40)
        for size in range(len(report)):
            self.assertNotIn("SECRET", self.said(report[:size], "names"))


if __name__ == "__main__":
    unittest.main()
