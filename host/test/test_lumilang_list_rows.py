#!/usr/bin/env python3
"""Build and run test_lumilang_list_rows.c: a list holds every item of its array, its rows past the 64th as the first 64.

    python3 host/test/test_lumilang_list_rows.py            build and run

@req UI-15 @req CAP-1
"""
import sys

from lumilang_cc import run

if __name__ == "__main__":
    # internal RAM is lvglcmp's counting allocator, as test_lumilang_oom.py's; a sanitizer sees a slot read past its run
    sys.exit(run("test_lumilang_list_rows", __doc__, cflags=[
        "-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=strdup"]))
