#!/usr/bin/env python3
"""Count long Ukrainian dialogue lines and token-count differences."""

import json
import re
from pathlib import Path

EN_PATH = Path("tools/lang/en/en_jp.json")
UK_PATH = Path("tools/lang/uk/ua.json")
TOKEN_RE = re.compile(r"\{[^{}]*\}")


def load_json(path):
    with path.open(encoding="utf-8") as handle:
        return json.load(handle)


def tokens(text):
    return TOKEN_RE.findall(text)


def lines_without_tokens(text):
    plain = TOKEN_RE.sub("", text)
    return [line for line in plain.split("\n") if line]


def counts(token_list):
    return (
        sum(1 for token in token_list if token == "{}"),
        sum(1 for token in token_list if token.startswith("{w")),
        sum(1 for token in token_list if token.startswith("{s")),
    )


def format_counts(triple):
    empty, w, s = triple
    return "{{}}={}, {{w..}}={}, {{s..}}={}".format(empty, w, s)


def md_cell(text):
    return str(text).replace("|", "\\|")


def main():
    en = load_json(EN_PATH)
    uk = load_json(UK_PATH)
    keys = sorted(key for key in set(en) & set(uk) if key.startswith("script "))

    if not keys:
        raise SystemExit("No shared keys starting with 'script ' were found.")

    long_rows = []
    token_rows = []

    for key in keys:
        en_text = en[key]
        uk_text = uk[key]
        en_tokens = tokens(en_text)
        uk_tokens = tokens(uk_text)
        en_lines = lines_without_tokens(en_text)
        uk_lines = lines_without_tokens(uk_text)
        en_max = max((len(line) for line in en_lines), default=0)
        uk_max = max((len(line) for line in uk_lines), default=0)
        _ = uk_max  # Defined by the task; no table prints it.

        for line in uk_lines:
            length = len(line)
            if length > en_max:
                long_rows.append((length - en_max, key, line, length, en_max))

        if counts(en_tokens) != counts(uk_tokens):
            token_rows.append((key, counts(en_tokens), counts(uk_tokens)))

    long_rows.sort(key=lambda row: (-row[0], row[1], row[2]))
    token_rows.sort(key=lambda row: row[0])

    print("## Table A - long lines")
    print("| key | UK line | UK length | en_max | difference |")
    print("|---|---|---:|---:|---:|")
    for difference, key, line, length, en_max in long_rows:
        print(
            "| `{}` | `{}` | {} | {} | {} |".format(
                md_cell(key),
                md_cell(line),
                length,
                en_max,
                difference,
            )
        )

    print()
    print("## Table B - token count")
    print("| key | EN counts | UK counts |")
    print("|---|---|---|")
    for key, en_counts, uk_counts in token_rows:
        print(
            "| `{}` | {} | {} |".format(
                md_cell(key),
                format_counts(en_counts),
                format_counts(uk_counts),
            )
        )

    print()
    print("## Table C - summary")
    print("| keys checked | rows in A | rows in B |")
    print("|---:|---:|---:|")
    print("| {} | {} | {} |".format(len(keys), len(long_rows), len(token_rows)))


if __name__ == "__main__":
    main()
