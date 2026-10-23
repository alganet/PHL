<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_mb_kr.h -- mbstring's two Korean encodings, EUC-KR
 * and UHC (CP949), cut from the oracle's own mbstring.
 *
 * Usage:  XDEBUG_MODE=off php build-aux/gen_mb_kr.php [<out-header>]
 *
 * Every (lead, trail) byte pair from 0x80..0xFF x 0x00..0xFF is decoded under
 * both names and every BMP code point encoded under both, and three facts the
 * sweep shows are asserted before anything is written:
 *   - UHC is a BIJECTION (17048 cells onto 17048 code points), so the encoder
 *     ships as an index into the decoder sorted by code point;
 *   - EUC-KR is UHC restricted to lead and trail 0xA1..0xFE, cell for cell;
 *   - a pair is one of three things: a character, ONE error character that
 *     takes both bytes, or an error for the lead alone with the trail read
 *     again as a character of its own. The third kind is emitted as (lead,
 *     first trail, last trail) runs per encoding; every other pair that is no
 *     character is the second kind.
 * The generator re-derives every pair from what it emits and refuses to write a
 * table that does not reproduce the sweep.
 */

$out = $argv[1] ?? (__DIR__ . '/../src/ph7/builtin_mb_kr.h');
const LEAD0 = 0x81, LEAD1 = 0xFE, TRAIL0 = 0x41, TRAIL1 = 0xFE;
const NCOL = TRAIL1 - TRAIL0 + 1;

function sweep(string $enc): array {
    $pairs = [];
    for ($l = 0x80; $l <= 0xFF; $l++) {
        for ($t = 0x00; $t <= 0xFF; $t++) {
            $s = chr($l) . chr($t);
            $u = mb_convert_encoding($s, 'UTF-32BE', $enc);
            $n = mb_strlen($s, $enc);
            $ok = mb_check_encoding($s, $enc);
            if ($n === 1 && $ok) {
                $pairs[$l][$t] = unpack('N', $u)[1];          /* a character */
            } elseif ($n === 1) {
                $pairs[$l][$t] = -1;                          /* one error, both bytes */
            } else {
                $pairs[$l][$t] = -2;                          /* the lead alone errs */
            }
        }
    }
    return $pairs;
}

$uhc = sweep('UHC');
$euc = sweep('EUC-KR');

/* the decoder table, from UHC */
$dec = array_fill(0, (LEAD1 - LEAD0 + 1) * NCOL, 0);
$seen = [];
for ($l = LEAD0; $l <= LEAD1; $l++) {
    for ($t = TRAIL0; $t <= TRAIL1; $t++) {
        $cp = $uhc[$l][$t];
        if ($cp >= 0) {
            if ($cp === 0 || $cp > 0xFFFF || isset($seen[$cp])) {
                fwrite(STDERR, sprintf("UHC is not a BMP bijection at %02X%02X\n", $l, $t));
                exit(1);
            }
            $seen[$cp] = true;
            $dec[($l - LEAD0) * NCOL + ($t - TRAIL0)] = $cp;
        }
    }
}
foreach ($uhc as $l => $row) {
    foreach ($row as $t => $cp) {
        if ($cp >= 0 && ($l < LEAD0 || $t < TRAIL0 || $t > TRAIL1)) {
            fwrite(STDERR, sprintf("UHC cell %02X%02X outside the window\n", $l, $t));
            exit(1);
        }
    }
}
/* the lead-alone runs, per encoding */
function runs(array $pairs): array {
    $r = [];
    foreach ($pairs as $l => $row) {
        $start = null;
        for ($t = 0; $t <= 0x100; $t++) {
            $alone = $t <= 0xFF && $row[$t] === -2;
            if ($alone && $start === null) {
                $start = $t;
            } elseif (!$alone && $start !== null) {
                $r[] = [$l, $start, $t - 1];
                $start = null;
            }
        }
    }
    return $r;
}
$runs = ['UHC' => runs($uhc), 'EUC-KR' => runs($euc)];

/* re-derive every pair from what will be written */
function derive(string $enc, int $l, int $t, array $dec, array $runs) {
    foreach ($runs[$enc] as [$rl, $lo, $hi]) {
        if ($rl === $l && $t >= $lo && $t <= $hi) {
            return -2;
        }
    }
    $cp = 0;
    if ($l >= LEAD0 && $l <= LEAD1 && $t >= TRAIL0 && $t <= TRAIL1) {
        $cp = $dec[($l - LEAD0) * NCOL + ($t - TRAIL0)];
    }
    if ($enc === 'EUC-KR' && ($l < 0xA1 || $t < 0xA1)) {
        $cp = 0;
    }
    return $cp ?: -1;
}
foreach (['UHC' => $uhc, 'EUC-KR' => $euc] as $enc => $pairs) {
    foreach ($pairs as $l => $row) {
        foreach ($row as $t => $want) {
            if (derive($enc, $l, $t, $dec, $runs) !== $want) {
                fwrite(STDERR, sprintf("%s pair %02X%02X does not re-derive\n", $enc, $l, $t));
                exit(1);
            }
        }
    }
}
/* the encoders: the inverse, and nothing else */
mb_substitute_character('none');
$enc = [];
foreach (['UHC', 'EUC-KR'] as $name) {
    for ($cp = 0x80; $cp <= 0xFFFF; $cp++) {
        if ($cp >= 0xD800 && $cp <= 0xDFFF) {
            continue;
        }
        $b = mb_convert_encoding(mb_chr($cp, 'UTF-8'), $name, 'UTF-8');
        if ($b === '') {
            continue;
        }
        $l = ord($b[0]);
        $t = ord($b[1]);
        $back = derive($name, $l, $t, $dec, $runs);
        if (strlen($b) !== 2 || $back !== $cp) {
            fwrite(STDERR, sprintf("%s encodes U+%04X as %s, not the decoder's inverse\n", $name, $cp, bin2hex($b)));
            exit(1);
        }
        if ($name === 'UHC') {
            $enc[$cp] = ($l - LEAD0) * NCOL + ($t - TRAIL0);
        }
    }
}
if (count($enc) !== count($seen)) {
    fwrite(STDERR, "UHC's encoder is not the decoder's inverse\n");
    exit(1);
}
ksort($enc);

/* --- emit ------------------------------------------------------------------ */
$h = "/*\n * Generated by build-aux/gen_mb_kr.php from php " . PHP_VERSION . "'s mbstring -- do not edit.\n"
   . " * UHC's cells over lead 0x" . sprintf('%02X', LEAD0) . "..0x" . sprintf('%02X', LEAD1)
   . " x trail 0x" . sprintf('%02X', TRAIL0) . "..0x" . sprintf('%02X', TRAIL1) . " (0: no character),\n"
   . " * the encoder as indexes into them sorted by code point, and per encoding the\n"
   . " * (lead, first trail, last trail) runs where the lead alone is the error.\n */\n";
$h .= sprintf("#define MB_KR_LEAD0  0x%02X\n#define MB_KR_LEAD1  0x%02X\n#define MB_KR_TRAIL0 0x%02X\n#define MB_KR_TRAIL1 0x%02X\n", LEAD0, LEAD1, TRAIL0, TRAIL1);
$h .= "#define MB_KR_NCOL   " . NCOL . "\n";
$emit = function (string $name, array $vals, string $type) {
    $s = "static const $type {$name}[" . count($vals) . "] = {\n";
    foreach (array_chunk($vals, 12) as $chunk) {
        $s .= "\t" . implode(',', array_map(fn($v) => sprintf('0x%04X', $v), $chunk)) . ",\n";
    }
    return $s . "};\n";
};
$h .= $emit('aMbKrDecode', $dec, 'sxu16');
$h .= $emit('aMbKrEncode', array_values($enc), 'sxu16');
foreach (['UHC' => 'aMbKrUhcAlone', 'EUC-KR' => 'aMbKrEucAlone'] as $name => $var) {
    $h .= "static const unsigned char {$var}[][3] = {\n";
    foreach ($runs[$name] as [$l, $lo, $hi]) {
        $h .= sprintf("\t{ 0x%02X, 0x%02X, 0x%02X },\n", $l, $lo, $hi);
    }
    $h .= "};\n";
}
file_put_contents($out, $h);
fwrite(STDERR, sprintf("wrote %s: %d cells, %d UHC and %d EUC-KR lead-alone runs\n",
    $out, count($seen), count($runs['UHC']), count($runs['EUC-KR'])));
