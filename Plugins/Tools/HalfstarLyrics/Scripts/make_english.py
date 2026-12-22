#!/usr/bin/env python3
"""Writes Content/Words/english.txt: how common a word is, its syllables and its last sounds.

Not a part of the build: only needed to make the file again. It takes the pronunciations of the CMU
dictionary (the index.js of the npm package "cmu-pronouncing-dictionary") and the folder of the word
lists of SCOWL ("scowl" in Debian), which say how common each word is.

    python3 make_english.py index.js /usr/share/dict/scowl > ../Content/Words/english.txt
"""
import re
import sys
from pathlib import Path

# One letter per sound; those of the vowels are in lower case
SOUNDS = {
    "AA": "a", "AE": "e", "AH": "u", "AO": "o", "AW": "w", "AY": "y", "EH": "h", "ER": "r", "EY": "j",
    "IH": "i", "IY": "q", "OW": "v", "OY": "x", "UH": "k", "UW": "z",
    "B": "B", "CH": "C", "D": "D", "DH": "E", "F": "F", "G": "G", "HH": "H", "JH": "J", "K": "K", "L": "L",
    "M": "M", "N": "N", "NG": "Q", "P": "P", "R": "R", "S": "S", "SH": "X", "T": "T", "TH": "O", "V": "V",
    "W": "W", "Y": "Y", "Z": "Z", "ZH": "I",
}
LEVELS = ["10", "20", "35", "40", "50", "55", "60"]
# Said and sung everywhere, and in no list of written words
SPOKEN = ("gonna wanna gotta kinda lemme gimme ain't y'all yeah yo oh ooh ah hey nah na la uh huh okay ok "
          "'bout 'cause 'em 'til 'round ma'am cop hood homie homies").split()


def common_words(folder):
    levels = {}
    for number, level in enumerate(LEVELS, 1):
        for file in sorted(Path(folder).glob(f"*.{level}")):
            if not re.match(r"(english|american|british)-(words|contractions|upper)\.", file.name):
                continue
            for word in file.read_text(encoding="latin-1").split():
                levels.setdefault(word.lower(), number)
    return levels


def main():
    levels = common_words(sys.argv[2])
    levels.update({word: min(levels.get(word, 2), 2) for word in SPOKEN})
    lines = []
    for word, phones in re.findall(r'^\s*"([^"]+)": "([^"]+)"', Path(sys.argv[1]).read_text(encoding="utf-8"), re.M):
        if word not in levels or not re.fullmatch(r"[a-z']+", word):
            continue
        phones = phones.split()
        vowels = [i for i, p in enumerate(phones) if p[-1].isdigit()]
        if not vowels:
            continue
        # A rhyme goes from the last vowel that is stressed to the end
        stressed = [i for i in vowels if phones[i][-1] != "0"] or vowels
        ending = "".join(SOUNDS[p.rstrip("012")] for p in phones[stressed[-1]:])
        lines.append(f"{word} {levels[word]}{len(vowels)}{ending}")
    sys.stdout.write("\n".join(sorted(lines)) + "\n")


if __name__ == "__main__":
    main()
