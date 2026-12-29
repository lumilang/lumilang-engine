#!/usr/bin/env python3
"""host/compat/string.h: its strlcpy and strlcat return and write what BSD's do - the length they tried to make, the
text cut to fit and always ended - on any libc, since the header names them apart from libc's. Also that harness.py's probe agrees with
the libc: the compat directory is on the include path exactly when the libc has neither. @req CI-68"""
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import harness  # noqa: E402

PROGRAM = r'''
#include <stdio.h>
#include <string.h>
#include <string.h>   /* host/compat/string.h, found first by -I */
static int bad;
#define CHECK(call, want_ret, want_text) do { size_t r = (call); if (r != (want_ret) || strncmp(b, want_text, sizeof b)) { \
    printf("FAIL line %d: %zu \"%s\", wanted %zu \"%s\"\n", __LINE__, r, b, (size_t) (want_ret), want_text); bad = 1; } } while (0)
int main(void)
{
    char b[8];
    memset(b, 'x', sizeof b); CHECK(strlcpy(b, "abc", sizeof b), 3, "abc");
    memset(b, 'x', sizeof b); CHECK(strlcpy(b, "abcdefghij", sizeof b), 10, "abcdefg");
    memset(b, 'x', sizeof b); CHECK(strlcpy(b, "1234567", sizeof b), 7, "1234567");
    memset(b, 'x', sizeof b); CHECK(strlcpy(b, "", sizeof b), 0, "");
    memset(b, 0, sizeof b); strcpy(b, "ab"); CHECK(strlcpy(b, "zzz", 0), 3, "ab");   /* capacity 0: untouched */
    strcpy(b, "ab"); CHECK(strlcat(b, "cd", sizeof b), 4, "abcd");
    strcpy(b, "abcde"); CHECK(strlcat(b, "fghij", sizeof b), 10, "abcdefg");
    strcpy(b, "abcdefg"); CHECK(strlcat(b, "h", sizeof b), 8, "abcdefg");
    memset(b, 'x', sizeof b); CHECK(strlcat(b, "h", sizeof b), 9, "xxxxxxxx");   /* no terminator in capacity: left alone */
    strcpy(b, ""); CHECK(strlcat(b, "", sizeof b), 0, "");
    return bad;
}
'''


def main():
    with tempfile.TemporaryDirectory() as scratch:
        source, exe = Path(scratch, "t.c"), Path(scratch, "t")
        source.write_text(PROGRAM)
        built = subprocess.run([harness.CC, "-std=gnu17", "-Wall", "-Wextra", "-Werror",
                                f"-I{harness.HOST / 'compat'}", str(source), "-o", str(exe)], capture_output=True, text=True)
        if built.returncode:
            print("test_strlcpy_compat: FAILED to build\n" + built.stderr)
            return 1
        ran = subprocess.run([str(exe)], capture_output=True, text=True)
        if ran.returncode:
            print("test_strlcpy_compat: FAILED\n" + ran.stdout)
            return 1
    has = harness.libc_has_strlcpy()
    on_path = harness.HOST / "compat" in harness.ENGINE_INCS
    if has == on_path:
        print(f"test_strlcpy_compat: FAILED, the libc {'has' if has else 'lacks'} strlcpy and the compat directory is {'' if on_path else 'not '}on the path")
        return 1
    print(f"test_strlcpy_compat: ok (libc {'has' if has else 'lacks'} strlcpy, compat directory {'not ' if has else ''}on the include path)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
