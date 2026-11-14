<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_gbk.h -- glibc's GBK (= its CP936) <-> Unicode table.
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_gbk.php [<out-header>]
 *
 * Cut from the oracle's iconv(): every lead 0x81..0xFE with every trail in
 * 0x40..0xFE but 0x7F (190 a lead) is decoded. glibc's GBK and CP936 answer
 * alike, cell for cell and code point for code point; php's mbstring CP936 is
 * this table plus the user-defined areas as private-use code points. The
 * reverse index holds the cell glibc ENCODES each code point into, asked of
 * the oracle; every decoded code point must encode back to its own cell.
 */

$out = $argv[1] ?? (__DIR__ . '/../src/ph7/builtin_gbk.h');
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));

if (!function_exists('iconv') || !defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc') {
    fwrite(STDERR, "the oracle's iconv must be glibc's\n");
    exit(1);
}
function gbk_index(int $l, int $t): int {
    return ($l - 0x81) * 190 + ($t <= 0x7E ? $t - 0x40 : $t - 0x41);
}
$fwd = [];
$cells = [];
for ($l = 0x81; $l <= 0xFE; $l++) {
    for ($t = 0x40; $t <= 0xFE; $t++) {
        if ($t === 0x7F) {
            continue;
        }
        $a = @iconv('GBK', 'UTF-8', chr($l) . chr($t));
        if ($a !== @iconv('CP936', 'UTF-8', chr($l) . chr($t))) {
            fwrite(STDERR, sprintf("GBK and CP936 differ at %02X%02X\n", $l, $t));
            exit(1);
        }
        if ($a === false || $a === '') {
            continue;
        }
        $u = mb_ord($a, 'UTF-8');
        if ($u > 0xFFFF || mb_strlen($a, 'UTF-8') !== 1) {
            fwrite(STDERR, sprintf("cell %02X%02X is not one BMP character\n", $l, $t));
            exit(1);
        }
        $fwd[gbk_index($l, $t)] = $u;
        $cells[$u][] = [$l, $t];
    }
}
$rev = [];
foreach ($cells as $u => $list) {
    $e = @iconv('UTF-8', 'GBK', mb_chr($u, 'UTF-8'));
    if ($e === false || strlen($e) !== 2) {
        fwrite(STDERR, sprintf("U+%04X decodes but does not encode\n", $u));
        exit(1);
    }
    $k = gbk_index(ord($e[0]), ord($e[1]));
    if (($fwd[$k] ?? null) !== $u) {
        fwrite(STDERR, sprintf("U+%04X encodes into a cell that is not its own\n", $u));
        exit(1);
    }
    $rev[$u] = $k;
}
ksort($rev);

/* php's mbstring CP936 reads every cell glibc leaves unassigned as a private-use
 * code point: the three user-defined areas by arithmetic (U+E000..U+E765, in
 * builtin_jis.c), and the rest -- 255 cells inside the GB 2312 rows -- as
 * U+E766.. in cell order. Those are derived here and checked against mbstring. */
function gbk_uda(int $l, int $t): bool {
    return ((($l >= 0xAA && $l <= 0xAF) || $l >= 0xF8) && $t >= 0xA1)
        || ($l >= 0xA1 && $l <= 0xA7 && $t < 0xA1);
}
mb_substitute_character('none');
$pua = [];
for ($l = 0x81; $l <= 0xFE; $l++) {
    for ($t = 0x40; $t <= 0xFE; $t++) {
        if ($t === 0x7F || isset($fwd[gbk_index($l, $t)]) || gbk_uda($l, $t)) {
            continue;
        }
        $want = 0xE766 + count($pua);
        $m = @mb_convert_encoding(chr($l) . chr($t), 'UTF-8', 'CP936');
        if ($m === '' || mb_ord($m, 'UTF-8') !== $want) {
            fwrite(STDERR, sprintf("mbstring's CP936 does not read %02X%02X as U+%04X\n", $l, $t, $want));
            exit(1);
        }
        $pua[] = gbk_index($l, $t);
    }
}
if (count($pua) !== 0xE864 - 0xE766 + 1) {
    fwrite(STDERR, "the private-use run is not U+E766..U+E864\n");
    exit(1);
}
/* ...and its encoder is many-to-one where the decoder is not: the CJK
 * compatibility ideographs and a few symbols are written into the cell of the
 * character they stand for. Every such code point, with its cell. */
$puaAt = array_flip($pua);
$extra = [];
for ($u = 0x80; $u < 0x10000; $u++) {
    if ($u >= 0xD800 && $u <= 0xDFFF) {
        continue;
    }
    $e = @mb_convert_encoding(mb_chr($u, 'UTF-8'), 'CP936', 'UTF-8');
    if (strlen($e) !== 2) {
        continue;
    }
    $k = gbk_index(ord($e[0]), ord($e[1]));
    $back = $fwd[$k] ?? (isset($puaAt[$k]) ? 0xE766 + $puaAt[$k] : null);
    if ($back === $u || ($back === null && $u >= 0xE000 && $u <= 0xE765)) {
        continue;
    }
    $extra[$u] = $k;
}

$n = count($rev);
$h = "/**\n" . $spdx
   . " *\n"
   . " * glibc's GBK <-> Unicode mapping table. GENERATED -- do not hand-edit;\n"
   . " * re-cut it with `XDEBUG_MODE=off php build-aux/gen_gbk.php`.\n"
   . " *\n"
   . " * aGbkUni is indexed by (lead-0x81)*190 + the trail's place in 0x40..0xFE\n"
   . " * without 0x7F, and holds the code point a cell stands for, or 0. aGbkRev is\n"
   . " * the cells ordered by the code point they carry (the table is one-to-one).\n"
   . " */\n"
   . "#define PH7_GBK_COUNT  " . $n . "\n\n"
   . "static const sxu16 aGbkUni[126 * 190] = {\n";
$row = [];
for ($i = 0; $i < 126 * 190; $i++) {
    $row[] = sprintf('0x%04X', $fwd[$i] ?? 0);
    if (count($row) === 12) { $h .= "\t" . implode(',', $row) . ",\n"; $row = []; }
}
if ($row) { $h .= "\t" . implode(',', $row) . ",\n"; }
$h .= "};\n\nstatic const sxu16 aGbkRev[PH7_GBK_COUNT] = {\n";
$row = [];
foreach ($rev as $u => $k) {
    $row[] = (string)$k;
    if (count($row) === 16) { $h .= "\t" . implode(',', $row) . ",\n"; $row = []; }
}
if ($row) { $h .= "\t" . implode(',', $row) . ",\n"; }
$h .= "};\n\n/* mbstring's CP936: the cells U+E766.. stand for, in order (see gen_gbk.php) */\n"
   . "static const sxu16 aGbkPua[" . count($pua) . "] = {\n";
$row = [];
foreach ($pua as $k) {
    $row[] = (string)$k;
    if (count($row) === 16) { $h .= "\t" . implode(',', $row) . ",\n"; $row = []; }
}
if ($row) { $h .= "\t" . implode(',', $row) . ",\n"; }
$h .= "};\n\n/* mbstring's CP936: code points written into another character's cell,\n"
   . " * as code point / cell pairs ordered by code point */\n"
   . "static const sxu16 aGbkMbFold[" . (2 * count($extra)) . "] = {\n";
$row = [];
foreach ($extra as $u => $k) {
    $row[] = sprintf('0x%04X,%d', $u, $k);
    if (count($row) === 8) { $h .= "\t" . implode(',', $row) . ",\n"; $row = []; }
}
if ($row) { $h .= "\t" . implode(',', $row) . ",\n"; }
$h .= "};\n";
file_put_contents($out, $h);
fprintf(STDOUT, "%s: %d cells, %d code points\n", $out, count($fwd), $n);
