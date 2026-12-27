#!/usr/bin/env python3
"""The lumilang documents a lumilangcheck loop covers: chosen examples' own, and others when they or what checks them changed. @req CI-12

    python3 lumilang/examples/doclist.py [--all | --changed REF]

Same choice as check_examples.py: the representative examples by default, --changed REF adds the examples
changed since REF; documents outside lumilang/examples/ are listed when changed, or all when the schema, lib or
manifest moved (REF empty or unreadable: all).
"""
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent))
from check_examples import ROOT, chosen, example_dirs, moved, scope_parser, shared_moved  # noqa: E402

# Fixtures that are wrong on purpose, and drafts. Joined, so ci_changes does not read them as an input of the OS job.
# panel/test/hostile_corpus/: the firmware's hostile inputs, refused or survived on purpose (its qemu_hostile.py drives them).
WRONG = ["/".join(p) + "/" for p in (("tools", "lumilang-lsp", "fixtures"), ("research",), ("host", "test", "hardening"),
                                     ("panel", "test", "hostile_corpus"))]
# Repeat edges in a shapes group the schema refuses on purpose (counts from state or past 255, state in a style or size, nesting).
WRONG += ["/".join(("lumilang", "test_template_break", name + ".lumi.json")) for name in ("count_256", "count_expression", "count_state", "group_in_widget_repeat", "group_resize", "nested_three", "nested_with_binding", "style_by_index", "style_opacity_state")]
OUTSIDE = ("*.lumi.json", ":!:lumilang/examples/", *(":!:" + w for w in WRONG))


def documents(args):
    """The documents an --all / --changed choice `args` covers, paths relative to the repository."""
    run = chosen(args, example_dirs())
    docs = [str(p.relative_to(ROOT)) for d in run for p in sorted(d.glob("*.lumi.json"))]
    others = subprocess.run(["git", "ls-files", "--", *OUTSIDE], capture_output=True, text=True, check=True, cwd=ROOT).stdout.split()
    paths = moved(args.changed) if args.changed is not None and not args.all else []
    if args.all or paths is None or shared_moved(paths):
        docs += others
    else:
        docs += [f for f in others if f in paths]
    return docs


def main():
    print("\n".join(documents(scope_parser(__doc__).parse_args())))


if __name__ == "__main__":
    main()
