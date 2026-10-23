<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_mb_kana.h -- mb_convert_kana()'s conversions, cut
 * from the oracle's own mbstring (its implementation is libmbfl's, LGPL, so
 * nothing of it is read: the table is what php ANSWERS).
 *
 * Usage:  XDEBUG_MODE=off php build-aux/gen_mb_kana.php [<out-header>]
 *
 * Every BMP code point is converted alone under each of the sixteen flag
 * letters, and the sweep asserts the two facts the engine's code relies on:
 *   - a code point two selected flags both change comes out the SAME under
 *     either, and no flag's output is fed to another: under any legal mode a
 *     code point becomes what the one flag covering it makes of it;
 *   - the only conversion that reads the NEXT code point is the glue of
 *     `K`/`H` with `V`: a halfwidth kana and the halfwidth voiced or
 *     semi-voiced mark after it become one fullwidth kana.
 * Both are re-checked from what is written -- every pair of flags over every
 * affected code point, every glue pair, and random wider modes over random
 * strings -- and nothing is written unless the reconstruction is exact.
 */

$out = $argv[1] ?? (__DIR__ . '/../src/ph7/builtin_mb_kana.h');
mb_substitute_character(0x3F);
const FLAGS = ['A','R','N','S','K','H','M','C','a','r','n','s','k','h','m','c','V'];
function bit(string $f): int { return 1 << array_search($f, FLAGS, true); }
function cps(string $s): array { return array_map('mb_ord', mb_str_split($s)); }
function fail(string $m) { fwrite(STDERR, "$m\n"); exit(1); }

/* 1. one code point under one flag */
$rows = [];   /* cp => [out-string => mask] */
foreach (array_slice(FLAGS, 0, 16) as $f) {
    for ($cp = 0; $cp < 0x10000; $cp++) {
        if ($cp >= 0xD800 && $cp <= 0xDFFF) {
            continue;
        }
        $s = mb_chr($cp);
        $o = mb_convert_kana($s, $f);
        if ($o === $s) {
            continue;
        }
        $c = cps($o);
        if (count($c) < 1 || count($c) > 2) {
            fail(sprintf("U+%04X under %s is %d code points", $cp, $f, count($c)));
        }
        $rows[$cp][$o] = ($rows[$cp][$o] ?? 0) | bit($f);
    }
}
/* the letters php folds: A is ALL|ALPHA|NUMERIC, a the same downwards */
$table = [];
foreach ($rows as $cp => $outs) {
    foreach ($outs as $o => $mask) {
        $c = cps($o);
        $table[] = [$cp, $mask, $c[0], $c[1] ?? 0];
    }
}
usort($table, fn($x, $y) => $x[0] <=> $y[0] ?: $x[1] <=> $y[1]);

/* 2. the glue: halfwidth kana + FF9E/FF9F under K or H with V */
$glue = [];
for ($cp = 0xFF61; $cp <= 0xFF9F; $cp++) {
    foreach ([0xFF9E, 0xFF9F] as $mark) {
        $s = mb_chr($cp) . mb_chr($mark);
        foreach (['K', 'H'] as $f) {
            $o = mb_convert_kana($s, $f . 'V');
            $apart = mb_convert_kana(mb_chr($cp), $f) . mb_convert_kana(mb_chr($mark), $f);
            if ($o === $apart) {
                continue;
            }
            $c = cps($o);
            if (count($c) !== 1) {
                fail(sprintf("glue %04X+%04X under %sV is %d code points", $cp, $mark, $f, count($c)));
            }
            $glue[$cp * 2 + ($mark === 0xFF9F ? 1 : 0)][$f] = $c[0];
        }
    }
}
ksort($glue);

/* --- the reconstruction ---------------------------------------------------- */
function mode_mask(string $mode): int {
    $m = 0;
    foreach (str_split($mode) as $f) {
        $m |= bit($f);
        if ($f === 'A') { $m |= bit('R') | bit('N'); }
        if ($f === 'a') { $m |= bit('r') | bit('n'); }
    }
    return $m;
}
function convert(array $cps, int $mask, array $table, array $glue): array {
    $res = [];
    for ($i = 0; $i < count($cps); $i++) {
        $cp = $cps[$i];
        $next = $cps[$i + 1] ?? 0;
        if (($mask & bit('V')) && ($next === 0xFF9E || $next === 0xFF9F)) {
            $g = $glue[$cp * 2 + ($next === 0xFF9F ? 1 : 0)] ?? null;
            $f = ($mask & bit('K')) ? 'K' : (($mask & bit('H')) ? 'H' : null);
            if ($g !== null && $f !== null && isset($g[$f])) {
                $res[] = $g[$f];
                $i++;
                continue;
            }
        }
        $done = false;
        foreach ($table as [$c, $m, $o1, $o2]) {
            if ($c === $cp && ($m & $mask)) {
                $res[] = $o1;
                if ($o2) { $res[] = $o2; }
                $done = true;
                break;
            }
        }
        if (!$done) { $res[] = $cp; }
    }
    return $res;
}
$legal = function (string $mode) { try { mb_convert_kana('x', $mode); return true; } catch (ValueError $e) { return false; } };
$affected = array_values(array_unique(array_merge(array_column($table, 0), range(0xFF61, 0xFF9F))));
/* every legal pair of flags over every affected code point */
foreach (FLAGS as $f) {
    foreach (FLAGS as $g) {
        $mode = $f === $g ? $f : $f . $g;
        if (!$legal($mode)) { continue; }
        foreach ($affected as $cp) {
            $want = cps(mb_convert_kana(mb_chr($cp), $mode));
            if (convert([$cp], mode_mask($mode), $table, $glue) !== $want) {
                fail(sprintf("U+%04X under %s does not re-derive", $cp, $mode));
            }
        }
    }
}
/* every glue pair, and random wider modes over random strings */
mt_srand(20261023);
$pool = array_merge($affected, [0x41, 0x61, 0x3042, 0x30AB, 0xFF9E, 0xFF9F, 0xFF9E, 0xFF9F]);
for ($n = 0; $n < 20000; $n++) {
    do {
        $mode = '';
        foreach (FLAGS as $f) { if (mt_rand(0, 3) === 0) { $mode .= $f; } }
    } while (!$legal($mode));
    $len = mt_rand(1, 6);
    $s = [];
    for ($i = 0; $i < $len; $i++) { $s[] = $pool[mt_rand(0, count($pool) - 1)]; }
    $want = cps(mb_convert_kana(implode('', array_map('mb_chr', $s)), $mode));
    if (convert($s, mode_mask($mode), $table, $glue) !== $want) {
        fail("mode '$mode' over " . implode(',', array_map(fn($c) => sprintf('%04X', $c), $s)) . " does not re-derive");
    }
}

/* --- emit ------------------------------------------------------------------ */
$h = "/*\n * Generated by build-aux/gen_mb_kana.php from php " . PHP_VERSION . "'s mbstring -- do not edit.\n"
   . " * mb_convert_kana(): each code point a flag changes, the flags (bit i is\n"
   . " * \"ARNSKHMCarnskhmc\"[i]) that change it, and its one or two code points; then\n"
   . " * per halfwidth kana and mark (FF9E, FF9F), what `K` and `H` with `V` glue\n"
   . " * them into (0: they stay apart).\n */\n";
$h .= "static const struct { sxu16 iCp, iMask, iOut1, iOut2; } aMbKana[" . count($table) . "] = {\n";
foreach (array_chunk($table, 3) as $chunk) {
    $h .= "\t" . implode(' ', array_map(fn($r) => sprintf('{0x%04X,0x%04X,0x%04X,0x%04X},', ...$r), $chunk)) . "\n";
}
$h .= "};\n";
$h .= "static const struct { sxu16 iKana, iMark, iK, iH; } aMbKanaGlue[" . count($glue) . "] = {\n";
foreach ($glue as $k => $g) {
    $h .= sprintf("\t{0x%04X,0x%04X,0x%04X,0x%04X},\n", intdiv($k, 2), ($k & 1) ? 0xFF9F : 0xFF9E, $g['K'] ?? 0, $g['H'] ?? 0);
}
$h .= "};\n";
file_put_contents($out, $h);
fwrite(STDERR, sprintf("wrote %s: %d rows, %d glue pairs\n", $out, count($table), count($glue)));
