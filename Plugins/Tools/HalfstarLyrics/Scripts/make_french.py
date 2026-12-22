#!/usr/bin/env python3
"""Writes Content/Words/french.txt: French words, the most common first.

Not a part of the build: only needed to make the file again. It takes fr_50k.txt of FrequencyWords
(https://github.com/hermitdave/FrequencyWords, content/2018/fr), the words of the subtitles of films, and
leaves out the names and what "hunspell", with its French dictionary, does not know.

    python3 make_french.py fr_50k.txt > ../Content/Words/french.txt
"""
import re
import subprocess
import sys
from pathlib import Path


def main():
    words = [line.split()[0] for line in Path(sys.argv[1]).read_text(encoding="utf-8").splitlines() if line.strip()]
    words = [w for w in words if re.fullmatch(r"[a-zàâäçéèêëîïôöùûüœæ]{2,}", w)]
    good = subprocess.run(["hunspell", "-d", "fr", "-i", "utf-8", "-G"], input="\n".join(words), capture_output=True, text=True, check=True).stdout.split()
    good = set(good)
    sys.stdout.write("\n".join(w for w in words if w in good) + "\n")


if __name__ == "__main__":
    main()
