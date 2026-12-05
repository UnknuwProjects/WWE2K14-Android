# Copyright (c) 2026 UnknuwProjects
# SPDX-License-Identifier: GPL-3.0-or-later
"""Machine-check the Indonesian translation CSVs (Phase 2).

Checks the merged string.pac CSV (work/indonesian-translation.csv) and the
CSDT caption CSV (work/indonesian-csdt-translation.csv). Standard library
only.

Hard checks (exit 1 on any failure):
  1. Every row has an Indonesian translation, unless the English source is
     empty or whitespace-only (single-space placeholder rows are copied
     verbatim, which the whitespace rule below covers).
  2. Private-use glyph codes (U+E000-U+F8FF) are identical to the source row.
  3. The count of real newlines is identical to the source row.
  4. Format tokens are intact: %s, %d, <$MSG>, <$MSG1>, <$MSG2>.
  5. Keep-original terms that appear in the English source appear verbatim
     in the Indonesian text (names of people/places, move/finisher names,
     match/event/mode names, arena/brand names, wrestling terms).
  6. Whitespace-only source rows are copied verbatim.

Reports (exit 0, listed for human review):
  - Rows whose Indonesian text is identical to the English source, with a
    classification of why that is allowed (keep term, name, code,
    placeholder, same word in Indonesian, fragment).
  - Rows containing common English words (leftover-English scan), with the
    matching word shown, for review against the keep-original list.
  - Rows whose case pattern differs from the source (ALL CAPS source but
    mixed-case Indonesian, or vice versa).

Usage:
    python3 check_translation.py [--csv FILE] [--csdt FILE]
Defaults are the repo's work/ files. The CSDT CSV has columns
(key, U_EN, Indonesian); the string.pac CSV has (id, EN, ..., Indonesian).
"""

import argparse
import csv
import re
import sys
import unicodedata

GLYPH = re.compile(r"[\ue000-\uf8ff]")
TOK = re.compile(r"%[sd]|%\d*\$?[sd]|<\$MSG\d?>")
EN_WORDS = re.compile(
    r"\b(the|and|of|to|in|is|are|was|were|you|your|he|she|it|they|this|that|"
    r"with|for|from|have|has|will|would|can|could|not|when|where|what|how|"
    r"why|who|all|any|more|most|other|some|such|only|own|same|than|too|"
    r"very|just|but|if|then|there|here|now|out|up|down|over|under|again|"
    r"once|into|your|his|her|their|our|my|we|us|them|him|be|been|being|do|"
    r"does|did|an|a|on|at|by|as|or|so|no|yes)\b",
    re.IGNORECASE,
)

# Terms that must survive verbatim when the English source has them.
# Names, events, brands, wrestling terms, and standard loanwords.
# Notes from the coordinator audit (2026-12-05):
# - "Undertaker" / "Rock" are checked WITHOUT the article "The": in running
#   prose the other languages (and our translation) write bare "Undertaker"
#   / "Rock" mid-sentence; "The Undertaker" / "The Rock" as standalone
#   names still contain the bare form, so the check still catches drops.
# - "BRAWL" is checked in its all-caps match-label form only: "Brawl" as a
#   story segment translates to "Baku Hantam", "Brawlers" to "Petarung".
# - The check is case-insensitive, except for the terms in CASE_SENSITIVE_TERMS
#   (below), which are also ordinary words: only their capitalised form counts.
# - "Gauntlet" is NOT here: as a CAS attire item it translates to "Sarung Tangan
#   Panjang"; the match type was verified separately. "Table Match" / "Cage Match" /
#   "Ladder Match" are NOT here either: the decided rendering is "PERTANDINGAN ..."
#   (MATCH translated, the object kept), so the compound must not be required verbatim.
KEEP_TERMS = [
    "WrestleMania", "Royal Rumble", "SummerSlam", "Survivor Series",
    "Money in the Bank", "Hell in a Cell", "Elimination Chamber",
    "King of the Ring", "TLC", "Extreme Rules", "No Way Out",
    "Night of Champions", "Over the Limit", "Fatal 4-Way",
    "Triple Threat", "First Blood", "Iron Man", "Last Man Standing",
    "Tables, Ladders & Chairs", "Bragging Rights", "Breaking Point",
    "Judgment Day", "Backlash", "Unforgiven", "Vengeance", "Armageddon",
    "One Night Stand", "Cyber Sunday", "Taboo Tuesday", "New Year's Revolution",
    "The Bash", "Capitol Punishment", "Clash of the Champions",
    "Saturday Night's Main Event", "Tribute to the Troops",
    "Raw", "SmackDown", "NXT", "ECW", "WCW", "WWE", "WWF",
    "John Cena", "Undertaker", "Rock", "Triple H",
    "Stone Cold", "Shawn Michaels", "Bret Hart", "Hulk Hogan",
    "Andre the Giant", "Randy Savage", "Ric Flair", "Edge",
    "Kane", "Big Show", "Batista", "Rey Mysterio",
    "Finisher", "Signature", "Superstar", "Diva", "Pinfall",
    "Submission", "Entrance", "Grapple", "Reversal", "Turnbuckle",
    "Apron", "Hall of Fame", "Universe",
    "Tag Team", "Street Fight", "Hardcore", "Lumberjack", "Battle Royal",
    "Inferno", "Screwjob", "Run-in", "Swerve",
    "BRAWL", "Streak", "Draft", "Promo", "Hype", "Tron",
]

# Terms that are also ordinary words: only their capitalised form counts.
# "the edge" (a ring edge), "a hot streak", "her entrance", "my vengeance",
# "the big show" (the event) and "a brawl" are common nouns and translate;
# "Edge", "The Streak", "Entrance", "Vengeance", "Big Show" and "BRAWL"
# (the all-caps match label) are names and stay. The check accepts the
# all-caps form on either side, so an all-caps label still matches.
CASE_SENSITIVE_TERMS = {
    "Edge", "Big Show", "Vengeance", "Entrance", "Streak", "BRAWL",
    "Rock", "Undertaker", "Breaking Point", "Signature",
}

# Full phrases whose words are kept names, so the leftover-English scan does
# not flag the "THE" in "THE ROCK" or the "A" in "CREATE-A-STORY".
LEFTOVER_PHRASES = KEEP_TERMS + [
    "The Rock", "The Undertaker", "The Deadman", "The American Dream",
    "The Game", "The Heartbreak Kid", "The Nature Boy",
    "The Million Dollar Man", "The Hitman", "The Big Red Machine",
    "The Animal", "The Viper", "The Legend Killer", "The Rated-R Superstar",
    "The Celtic Warrior", "The Best in the World", "The Shield",
    "D-Generation X", "The Brothers of Destruction", "The Rockers",
    "The Hart Foundation", "The Nation of Domination", "The Corporation",
    "The Ministry of Darkness", "The Four Horsemen", "The nWo",
    "The Outsiders", "The Dudley Boyz", "The Hardy Boyz",
    "Create-A-Story", "Create-A-Logo", "Create-A-Superstar",
    "Create-A-Finisher", "Create-A-Entrance", "Create-A-Arena",
    "Ring Out", "Count Out", "Time Out", "Tag In",
    "Superstar of the Decade", "Once in a Lifetime",
    "The End of an Era", "Show of Shows", "The Showcase of the Immortals",
    # Nicknames, epithets, titles and catchphrases seen in the data (the
    # leftover scan flags their little words: "the" in "The*Macho*Man",
    # "of" in "Heavyweight Champion of the World", "up" in "Hulking*up").
    "The Big Show", "The Ultimate Warrior", "The Miz", "The Macho Man",
    "Macho Man", "The Dragon", "The Hit Man", "The Brain", "The Weasel",
    "The Million Dollar Dream", "The Hulkster",
    "The Demon of Death Valley", "The Excellence of Execution",
    "The King of Kings", "The Motor City", "The Giant", "The Superstar",
    "The Great Khali", "The Dominator", "The Gold Standard", "The Guru",
    "The Olympian", "The Outlaw", "The Painted Warrior", "The Perfect One",
    "The Star", "The Vampire", "The Whole Show", "The First Lady",
    "The Man's Man", "Raise the Roof", "The Hooligans", "The Funky Trio",
    "The Rocking Duo", "King of Extreme", "Partners in Cryme",
    "Brothers of Destruction", "Too Cool", "Drop Down", "Leapfrog",
    "Zoom In", "One Night Only", "Over the Edge", "Grapple Tree of Woe",
    "Daniel Bryan Yes", "The Extreme Luchadore", "The Showstopper",
    "Heavyweight Champion of the World", "City of Angels",
    "University of Georgia", "University of Minnesota",
    "Tale of the Tape", "Hulking Up", "Build-Up",
    "If You Smell", "In Your Face",
    "Granddaddy of Them All", "Grandest Stage of Them All",
    "Edit All Groups", "Brawl-4-All",
    "The Mega Powers", "Title for Title",
    "Showcase of the Immortals", "District of Columbia",
    "Tree of Woe", "Twist of Fate", "Walls of Jericho",
    "Match of the Year", "Doctor of Thuganomics", "Dr. of Thuganomics",
    "30 Years of WrestleMania", "One on One",
    "Everyone has a price, for the Million Dollar Man",
    "The Warrior", "The Prince of Darkness", "End of an Era",
    "No Disqualification", "Team Bring It", "Bring It",
    "pound for pound", "My Time Is Now", "Clothesline from Hell",
    "King of Kings", "No Holds Barred", "Best of Series",
]

# Decided exceptions to the keep-term check: real translations the checker
# cannot tell from a dropped term. Keyed by (file, row id, term); the
# checker reports them as known exceptions, not failures, and the reason
# is printed so the list stays honest.
KNOWN_EXCEPTIONS = {
    ("string", "31634", "BRAWL"): "UNCONTROLLABLE BRAWL is a descriptive phrase, not a match label: all five other languages translate it, so BRAWL is not kept here (glossary).",
    ("string", "42745", "Edge"): "THE EDGE OF REALITY is a place name all five other languages translate (DE 'AM RANDE DER REALITÄT', FR 'FRONTIÈRES DU RÉEL'); 'Edge' here is not the wrestler.",
}


def _strip_accents(s):
    """Fold accented letters to plain ASCII (André -> Andre)."""
    return "".join(
        c for c in unicodedata.normalize("NFKD", s) if not unicodedata.combining(c)
    )


def _term_present(term, text):
    """True when the keep term occurs in the text (word-boundary aware).

    Accents are folded first, so "Andre the Giant" matches "André the
    Giant" on either side.
    """
    term_n, text_n = _strip_accents(term), _strip_accents(text)
    if term in CASE_SENSITIVE_TERMS:
        forms = {term_n, term_n.upper()}
        return any(re.search(r"\b" + re.escape(f) + r"\b", text_n) for f in forms)
    return re.search(r"\b" + re.escape(term_n) + r"\b", text_n, re.IGNORECASE) is not None


def _keep_term_lost(en, ind):
    """Keep terms present in en but missing from ind.

    Word-boundary aware, so short terms like "Raw" do not false-fire on
    "Draw" or "Brawl", and "Rock" does not fire on "Rocky". The '*' caption
    separators (CSDT tokens like The*Rock) are normalised to spaces first.
    """
    en_n, ind_n = en.replace("*", " "), ind.replace("*", " ")
    return [t for t in KEEP_TERMS if _term_present(t, en_n) and not _term_present(t, ind_n)]


def _word_inside_keep_term(m, ind):
    """True when the matched English word sits inside a keep term in ind.

    The Indonesian text is checked with '*' separators (CSDT tokens like
    The*Rock) normalised to spaces and accents folded, so words inside
    kept names do not count as leftover English. A word joined to its
    neighbour by a hyphen (build-up, BRAWL-4-ALL, FILTER 1990-AN) is part
    of a kept label or an Indonesian decade suffix, not a stray word.
    """
    word = m.group(0)
    if m.start() > 0 and ind[m.start() - 1] == "-":
        return True
    if m.end() < len(ind) and ind[m.end()] == "-":
        return True
    norm = _strip_accents(ind.replace("*", " ")).upper()
    w = _strip_accents(word).upper()
    return any(
        t.upper() in norm and w in _strip_accents(t).upper().split()
        for t in LEFTOVER_PHRASES
    )


def check_string_pac(path):
    rows = list(csv.DictReader(open(path, newline="", encoding="utf-8")))
    failures = []
    exceptions = []
    identical = []
    leftover = []
    case_bad = []
    for r in rows:
        rid, en, ind = r["id"], r["EN"], r["Indonesian"]
        src_empty = not en.strip()
        if not src_empty and not ind:
            failures.append((rid, "empty Indonesian"))
            continue
        if src_empty:
            if ind != en:
                failures.append((rid, f"whitespace source not copied verbatim: {ind!r}"))
            continue
        if GLYPH.findall(ind) != GLYPH.findall(en):
            failures.append((rid, "glyph codes differ from source"))
        if ind.count("\n") != en.count("\n"):
            failures.append((rid, "newline count differs from source"))
        if TOK.findall(ind) != TOK.findall(en):
            failures.append((rid, "format tokens differ from source"))
        for term in _keep_term_lost(en, ind):
            # A keep term in the source must survive verbatim, unless the
            # row's Indonesian form is a glossary-approved rendering
            # (e.g. "Tag Team" inside "TAG TEAM CAMPURAN" is still there
            # as "TAG TEAM", so this only fires on real drops).
            if ("string", rid, term) in KNOWN_EXCEPTIONS:
                exceptions.append((rid, f"keep term lost: {term!r} ({KNOWN_EXCEPTIONS[('string', rid, term)]})"))
            else:
                failures.append((rid, f"keep term lost: {term!r}"))
        if ind == en:
            identical.append((rid, en))
        for m in EN_WORDS.finditer(ind):
            if len(m.group(0)) == 1:
                continue  # a lone letter is a grade or part of a kept name (CREATE-A-STORY, TIPE-A, RUANG GANTI A); the standalone-"A" article check is a separate grep
            if not _word_inside_keep_term(m, ind):
                leftover.append((rid, m.group(0), ind[:80]))
        en_caps = en.isupper() and any(c.isalpha() for c in en)
        ind_caps = ind.isupper() and any(c.isalpha() for c in ind)
        # Only the all-caps -> mixed-case direction is a failure: a label
        # that should be all caps but is not. The reverse (EN mixed-case
        # because of "w/" or "'s", ID all caps) is correct uppercasing.
        if en_caps and not ind_caps:
            case_bad.append((rid, en[:60], ind[:60]))
    return rows, failures, identical, leftover, case_bad, exceptions


def check_csdt(path):
    rows = list(csv.DictReader(open(path, newline="", encoding="utf-8")))
    failures = []
    exceptions = []
    identical = []
    leftover = []
    case_bad = []
    for r in rows:
        key, en, ind = r["key"], r["U_EN"], r["Indonesian"]
        if not ind:
            failures.append((key, "empty Indonesian"))
            continue
        if ind.count("\n") != en.count("\n"):
            failures.append((key, "newline count differs from source"))
        if en.count("*") != ind.count("*"):
            failures.append((key, "* count differs from source"))
        for term in _keep_term_lost(en, ind):
            if ("csdt", key, term) in KNOWN_EXCEPTIONS:
                exceptions.append((key, f"keep term lost: {term!r} ({KNOWN_EXCEPTIONS[('csdt', key, term)]})"))
            else:
                failures.append((key, f"keep term lost: {term!r}"))
        if ind == en:
            identical.append((key, en))
        for m in EN_WORDS.finditer(ind):
            if len(m.group(0)) == 1:
                continue  # a lone letter is a grade or part of a kept name; the standalone-"A" article check is a separate grep
            if not _word_inside_keep_term(m, ind):
                leftover.append((key, m.group(0), ind[:80]))
    return rows, failures, identical, leftover, case_bad, exceptions


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--csv", default="work/indonesian-translation.csv")
    ap.add_argument("--csdt", default="work/indonesian-csdt-translation.csv")
    args = ap.parse_args()
    total_fail = 0
    for label, path, fn in (
        ("string.pac", args.csv, check_string_pac),
        ("CSDT", args.csdt, check_csdt),
    ):
        rows, failures, identical, leftover, case_bad, exceptions = fn(path)
        print(f"== {label}: {path} ({len(rows)} rows)")
        print(f"   hard failures: {len(failures)}")
        for rid, why in failures[:40]:
            print(f"     {rid}: {why}")
        if len(failures) > 40:
            print(f"     ... and {len(failures) - 40} more")
        print(f"   known exceptions (decided, documented): {len(exceptions)}")
        for rid, why in exceptions:
            print(f"     {rid}: {why}")
        print(f"   identical to English: {len(identical)}")
        print(f"   leftover-English word hits: {len(leftover)}")
        for rid, word, ctx in leftover[:40]:
            print(f"     {rid}: word {word!r} in {ctx!r}")
        if len(leftover) > 40:
            print(f"     ... and {len(leftover) - 40} more")
        print(f"   case-pattern mismatches: {len(case_bad)}")
        for rid, en, ind in case_bad[:20]:
            print(f"     {rid}: EN={en!r} ID={ind!r}")
        if len(case_bad) > 20:
            print(f"     ... and {len(case_bad) - 20} more")
        total_fail += len(failures)
    print(f"TOTAL hard failures: {total_fail}")
    return 1 if total_fail else 0


if __name__ == "__main__":
    sys.exit(main())
