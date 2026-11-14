<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_big5.h -- glibc's BIG5 <-> Unicode mapping table.
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_big5.php [<out-header>]
 *
 * Cut from the oracle's iconv(): every lead 0xA1..0xF9 with every trail in
 * 0x40..0x7E and 0xA1..0xFE (157 a lead) is decoded. php's mbstring BIG-5 is a
 * different table (it carries the ETEN extensions), so this is glibc's alone.
 * Ten code points are the target of two cells; the reverse index holds the
 * cell glibc ENCODES each code point into, asked of the oracle, so the
 * duplicate cells decode but are never written. Every decoded code point must
 * encode back to a cell that decodes to it, or the generator stops.
 */

$out = $argv[1] ?? (__DIR__ . '/../src/ph7/builtin_big5.h');
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));

if (!function_exists('iconv') || !defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc') {
    fwrite(STDERR, "the oracle's iconv must be glibc's\n");
    exit(1);
}
function big5_index(int $l, int $t): int {
    return ($l - 0xA1) * 157 + ($t <= 0x7E ? $t - 0x40 : 0x3F + $t - 0xA1);
}
$fwd = [];
$cells = [];
for ($l = 0xA1; $l <= 0xF9; $l++) {
    for ($t = 0x40; $t <= 0xFE; $t++) {
        if ($t > 0x7E && $t < 0xA1) {
            continue;
        }
        $a = @iconv('BIG5', 'UTF-8', chr($l) . chr($t));
        if ($a === false || $a === '') {
            continue;
        }
        $u = mb_ord($a, 'UTF-8');
        if ($u > 0xFFFF || mb_strlen($a, 'UTF-8') !== 1) {
            fwrite(STDERR, sprintf("cell %02X%02X is not one BMP character\n", $l, $t));
            exit(1);
        }
        $fwd[big5_index($l, $t)] = $u;
        $cells[$u][] = [$l, $t];
    }
}
$rev = [];
foreach ($cells as $u => $list) {
    $e = @iconv('UTF-8', 'BIG5', mb_chr($u, 'UTF-8'));
    if ($e === false || strlen($e) !== 2) {
        fwrite(STDERR, sprintf("U+%04X decodes but does not encode\n", $u));
        exit(1);
    }
    $k = big5_index(ord($e[0]), ord($e[1]));
    if (($fwd[$k] ?? null) !== $u) {
        fwrite(STDERR, sprintf("U+%04X encodes into a cell that is not its own\n", $u));
        exit(1);
    }
    $rev[$u] = $k;
}
ksort($rev);

$n = count($rev);
$h = "/**\n" . $spdx
   . " *\n"
   . " * glibc's BIG5 <-> Unicode mapping table. GENERATED -- do not hand-edit;\n"
   . " * re-cut it with `XDEBUG_MODE=off php build-aux/gen_big5.php`.\n"
   . " *\n"
   . " * aBig5Uni is indexed by (lead-0xA1)*157 + the trail's place in 0x40..0x7E,\n"
   . " * 0xA1..0xFE, and holds the code point a cell stands for, or 0. aBig5Rev is\n"
   . " * the cell glibc writes each code point into, ordered by code point (ten\n"
   . " * code points have a second cell, which decodes and is never written).\n"
   . " */\n"
   . "#define PH7_BIG5_COUNT  " . $n . "\n\n"
   . "static const sxu16 aBig5Uni[89 * 157] = {\n";
$row = [];
for ($i = 0; $i < 89 * 157; $i++) {
    $row[] = sprintf('0x%04X', $fwd[$i] ?? 0);
    if (count($row) === 12) { $h .= "\t" . implode(',', $row) . ",\n"; $row = []; }
}
if ($row) { $h .= "\t" . implode(',', $row) . ",\n"; }
$h .= "};\n\nstatic const sxu16 aBig5Rev[PH7_BIG5_COUNT] = {\n";
$row = [];
foreach ($rev as $u => $k) {
    $row[] = (string)$k;
    if (count($row) === 16) { $h .= "\t" . implode(',', $row) . ",\n"; $row = []; }
}
if ($row) { $h .= "\t" . implode(',', $row) . ",\n"; }
$h .= "};\n";
file_put_contents($out, $h);
fprintf(STDOUT, "%s: %d cells, %d code points\n", $out, count($fwd), $n);
