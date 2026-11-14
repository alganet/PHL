<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_iconv_cand.h -- the transliteration candidates glibc
 * tries BEFORE its ASCII answer, cut from the oracle's own iconv.
 *
 * Usage:  XDEBUG_MODE=off php build-aux/gen_iconv_cand.php [<out-header>]
 *
 * glibc's table holds an ORDERED list of replacements per code point and writes
 * the first one the target can hold whole, so `Ǣ` is `Æ` for a Latin page and
 * `AE` for ASCII, and a Greek math letter is the plain Greek letter wherever the
 * target has Greek. The last entry of every list is the ASCII answer
 * builtin_iconv_translit.h already carries; this sweep recovers the entries in
 * front of it. For every code point a target cannot hold, each target below is
 * asked for its //TRANSLIT answer; an answer that is not the ASCII one is a
 * candidate, and a candidate A comes before B when some target chose A while it
 * could have held B. The table is then re-applied to every target and code
 * point, and the generator refuses to write one that does not reproduce the
 * sweep -- except the rows in KNOWN_MISSES, which no candidate list explains.
 */

$out = $argv[1] ?? (__DIR__ . '/../src/ph7/builtin_iconv_cand.h');

/* Every code set builtin_iconv.c converts into that cannot hold all of Unicode,
 * spelled as the oracle's iconv takes them. */
const TARGETS = ['ISO-8859-1', 'CP1252', 'CP1254', 'ISO-8859-2', 'ISO-8859-3', 'ISO-8859-4',
    'ISO-8859-5', 'ISO-8859-6', 'ISO-8859-7', 'ISO-8859-8', 'ISO-8859-9', 'ISO-8859-10',
    'ISO-8859-13', 'ISO-8859-14', 'ISO-8859-15', 'ISO-8859-16', 'CP1251', 'IBM866', 'KOI8-R',
    'KOI8-U', 'ARMSCII-8', 'IBM850', 'ISO-2022-JP', 'UCS-2LE', 'EUC-KR', 'CP949', 'EUC-JP', 'EUC-CN', 'BIG5', 'GBK',
    'CP932', 'EUC-JP-MS', 'IBM943', 'BIG5-HKSCS', 'ISO-2022-CN'];
/* (SJIS is not among them: its 0x5C and 0x7E read back as the yen sign and the
 * overline, so its ASCII answers would pass for candidates. It holds nothing
 * EUC-JP's sweep does not already cover.) */
/* ㎕ into ISO-2022-JP: glibc writes the JIS X 0208 cell of µ WITHOUT the shift
 * into that set, so its answer is the two ASCII bytes `&L` -- a defect of
 * glibc's stateful transliteration, not a candidate anyone could choose. */
/* Into ISO-2022-CN the answer is the candidate, but glibc's own reading of it
 * is not: a designation written inside SO (`〔` from GB 2312, then `勝` from
 * plane 1 for 🉇) does not change the set until the next SO, so the plane-1
 * bytes read back as GB 2312 -- and ㎕ there keeps the shift a failed
 * candidate's converted prefix made. */
/* Candidates no target can show, because every target refuses them: glibc's
 * own lists (localedata/locales/translit_cjk_compat) open with them -- `μℓ`
 * for ㎕, `m∕s²` for ㎨, `rad∕s²` for ㎯ -- and a stateful target keeps the
 * shift such a candidate's converted prefix made, so ISO-2022-JP writes ㎕'s
 * μ with no shift in front of it. */
const UNSEEN_FIRST = [0x3395 => "\u{3bc}\u{2113}", 0x33A8 => "m\u{2215}s\u{b2}", 0x33AF => "rad\u{2215}s\u{b2}"];
const KNOWN_MISSES = ['3395 ISO-2022-JP', '3395 ISO-2022-CN', '1F247 ISO-2022-CN', '1F248 ISO-2022-CN'];

if (!defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc') {
    fwrite(STDERR, "the oracle's iconv must be glibc's\n");
    exit(1);
}

function holds(string $text, string $target): bool {
    return $text === '' || @iconv('UTF-8', $target, $text) !== false;
}

$rows = [];
$answers = [];
for ($cp = 0x80; $cp < 0x110000; $cp++) {
    /* the surrogates are no characters; planes 3..13 hold nothing glibc has a
     * rule for; and the TAG block never reaches the table -- builtin_iconv.c
     * drops it, or answers `?` into ISO-2022-JP, before transliterating */
    if (($cp >= 0xD800 && $cp <= 0xDFFF) || ($cp >= 0x30000 && $cp < 0xE0000)
        || ($cp >> 7) === (0xE0000 >> 7)) {
        continue;
    }
    $ch = mb_chr($cp, 'UTF-8');
    $ascii = iconv('UTF-8', 'ASCII//TRANSLIT', $ch);
    $chosen = [];
    $raw = [];
    foreach (TARGETS as $t) {
        if (@iconv('UTF-8', $t, $ch) !== false) {
            continue;
        }
        $bytes = iconv('UTF-8', "$t//TRANSLIT", $ch);
        $text = iconv($t, 'UTF-8', $bytes);
        $answers[$cp][$t] = $text;
        $raw[$t] = $bytes;
        /* an answer that does not survive the round trip is no candidate */
        if ($text !== $ascii && @iconv('UTF-8', $t, $text) === $bytes) {
            $chosen[$t] = $text;
        }
    }
    /* A text a target holds while answering the ASCII fallback is no
     * candidate: glibc would have written it there. (IBM943 writes U+2225 into
     * 0x8161 and reads it back as U+2016, which EUC-JP holds and refuses.) */
    $bad = [];
    foreach (array_unique(array_values($chosen)) as $c) {
        foreach ($answers[$cp] as $u => $a) {
            if ($a === $ascii && holds($c, $u)) {
                $bad[$c] = true;
                break;
            }
        }
    }
    /* A target that writes a candidate into a cell it READS back as another
     * character -- EUC-JP puts the overline in 0x7E, which reads as `~` --
     * chose the candidate another target names, not what it reads back. */
    foreach ($chosen as $t => $text) {
        foreach ($chosen as $u => $other) {
            if ($other !== $text && !isset($bad[$other]) && @iconv('UTF-8', $t, $other) === $raw[$t]) {
                $chosen[$t] = $other;
                $answers[$cp][$t] = $other;
                break;
            }
        }
    }
    if (!$chosen) {
        continue;
    }
    $cand = array_values(array_unique(array_values($chosen)));
    $before = [];
    foreach ($chosen as $t => $a) {
        foreach ($cand as $b) {
            if ($b !== $a && holds($b, $t)) {
                $before[$a][$b] = true;
            }
        }
    }
    usort($cand, fn($x, $y) => isset($before[$x][$y]) ? -1 : (isset($before[$y][$x]) ? 1 : 0));
    if (isset(UNSEEN_FIRST[$cp])) {
        array_unshift($cand, UNSEEN_FIRST[$cp]);
    }
    $rows[$cp] = ['ascii' => $ascii, 'cand' => $cand];
}

$misses = [];
foreach ($answers as $cp => $perTarget) {
    foreach ($perTarget as $t => $want) {
        $got = $rows[$cp]['ascii'] ?? iconv('UTF-8', 'ASCII//TRANSLIT', mb_chr($cp, 'UTF-8'));
        foreach ($rows[$cp]['cand'] ?? [] as $c) {
            if (holds($c, $t)) {
                $got = $c;
                break;
            }
        }
        if ($got !== $want) {
            $misses[] = sprintf('%X %s', $cp, $t);
        }
    }
}
if ($misses !== KNOWN_MISSES) {
    fwrite(STDERR, "the table does not reproduce the sweep:\n  " . implode("\n  ", $misses) . "\n");
    exit(1);
}

/* One pool of UTF-8 text, each distinct candidate stored once. */
$pool = '';
$at = [];
$entries = [];
foreach ($rows as $cp => $r) {
    foreach ($r['cand'] as $c) {
        if (!isset($at[$c])) {
            $at[$c] = strlen($pool);
            $pool .= $c;
        }
        $entries[] = sprintf('{0x%X,%d,%d}', $cp, $at[$c], strlen($c));
    }
}
if (strlen($pool) > 0xFFFF) {
    fwrite(STDERR, "the pool outgrew a 16-bit offset\n");
    exit(1);
}

$h = "/*\n * Generated by build-aux/gen_iconv_cand.php from php " . PHP_VERSION
    . "'s iconv (glibc) -- do not edit.\n"
    . " * " . count($rows) . " code points, " . count($entries) . " candidates in glibc's order, the text UTF-8;\n"
    . " * rows sorted by code point, a code point's candidates adjacent.\n */\n";
$h .= "static const char zIcvCand[] =\n";
foreach (str_split($pool, 48) as $chunk) {
    /* a digit straight after an octal escape is escaped too: the C string
     * means the same either way, but MSVC warns (C4125) and /WX fails */
    $lit = '';
    $esc = false;
    foreach (str_split($chunk) as $c) {
        $o = ord($c);
        $esc = $o < 0x20 || $o > 0x7E || $c === '"' || $c === '\\' || $c === '?' || ($esc && ctype_digit($c));
        $lit .= $esc ? sprintf('\\%03o', $o) : $c;
    }
    $h .= "\t\"" . $lit . "\"\n";
}
$h = rtrim($h, "\n") . ";\n";
$h .= "static const icv_translit aIcvCand[] = {\n";
foreach (array_chunk($entries, 6) as $line) {
    $h .= "\t" . implode(', ', $line) . ",\n";
}
$h .= "};\n";
file_put_contents($out, $h);
printf("%s: %d code points, %d candidates, %d bytes of text\n", $out, count($rows), count($entries), strlen($pool));
