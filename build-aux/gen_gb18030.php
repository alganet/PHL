<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_gb18030.h -- what glibc's GB18030 adds to GBK.
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_gb18030.php [<out-header>]
 *
 * GB18030's two-byte cells are GBK's (builtin_gbk.h), with every cell GBK
 * leaves unassigned read the way php's mbstring CP936 reads it (the
 * user-defined areas by arithmetic, the 255 others in cell order) -- except
 * where the 2005 standard gave a cell a real character: those are OVERRIDES,
 * cell and code point. Its four-byte sequences 81308130..8431A439 are the rest
 * of the BMP in order, written here as RUNS (first linear index, first code
 * point, length); 90308130.. is U+10000.. by arithmetic. Every decode and
 * every BMP encode the tables imply is checked against the oracle's iconv().
 */

$out = $argv[1] ?? (__DIR__ . '/../src/ph7/builtin_gb18030.h');
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));

if (!function_exists('iconv') || !defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc') {
    fwrite(STDERR, "the oracle's iconv must be glibc's\n");
    exit(1);
}
function gbk_index(int $l, int $t): int {
    return ($l - 0x81) * 190 + ($t <= 0x7E ? $t - 0x40 : $t - 0x41);
}
function uda(int $l, int $t): ?int {
    if ((($l >= 0xAA && $l <= 0xAF) || $l >= 0xF8) && $t >= 0xA1) {
        return 0xE000 + 94 * ($l >= 0xF8 ? $l - 0xF2 : $l - 0xAA) + ($t - 0xA1);
    }
    if ($l >= 0xA1 && $l <= 0xA7 && $t < 0xA1) {
        return 0xE4C6 + 96 * ($l - 0xA1) + $t - ($t >= 0x80 ? 0x41 : 0x40);
    }
    return null;
}
$cp1 = function (string $s): ?int {
    $a = @iconv('GB18030', 'UTF-8', $s);
    return ($a === false || $a === '' || mb_strlen($a, 'UTF-8') !== 1) ? null : mb_ord($a, 'UTF-8');
};
/* the base scheme: GBK, then the private-use reading of GBK's holes */
$base = [];
$rank = 0;
for ($l = 0x81; $l <= 0xFE; $l++) {
    for ($t = 0x40; $t <= 0xFE; $t++) {
        if ($t === 0x7F) {
            continue;
        }
        $g = @iconv('GBK', 'UTF-8', chr($l) . chr($t));
        if ($g !== false && $g !== '') {
            $base[gbk_index($l, $t)] = mb_ord($g, 'UTF-8');
        } elseif (($u = uda($l, $t)) !== null) {
            $base[gbk_index($l, $t)] = $u;
        } else {
            $base[gbk_index($l, $t)] = 0xE766 + $rank++;
        }
    }
}
$over = [];
$two = [];
for ($l = 0x81; $l <= 0xFE; $l++) {
    for ($t = 0x40; $t <= 0xFE; $t++) {
        if ($t === 0x7F) {
            continue;
        }
        $k = gbk_index($l, $t);
        $u = $cp1(chr($l) . chr($t));
        if ($u === null) {
            fwrite(STDERR, sprintf("GB18030 leaves %02X%02X unassigned\n", $l, $t));
            exit(1);
        }
        if ($u !== $base[$k]) {
            $over[$k] = $u;
        }
        $two[$u] = $k;
    }
}
/* the four-byte BMP sequences, as runs */
$runs = [];
$four = [];
for ($i = 0; $i < 39420; $i++) {
    $b = chr(0x81 + intdiv($i, 12600)) . chr(0x30 + intdiv($i % 12600, 1260))
       . chr(0x81 + intdiv($i % 1260, 10)) . chr(0x30 + $i % 10);
    $u = $cp1($b);
    if ($u === null || $u > 0xFFFF || isset($two[$u]) || isset($four[$u])) {
        fwrite(STDERR, sprintf("four-byte index %d is not a fresh BMP code point\n", $i));
        exit(1);
    }
    $four[$u] = $i;
    $n = count($runs);
    if ($n && $runs[$n - 1][0] + $runs[$n - 1][2] === $i && $runs[$n - 1][1] + $runs[$n - 1][2] === $u) {
        $runs[$n - 1][2]++;
    } else {
        $runs[] = [$i, $u, 1];
    }
}
/* every BMP code point encodes where the tables say */
for ($u = 0x80; $u <= 0xFFFF; $u++) {
    if ($u >= 0xD800 && $u <= 0xDFFF) {
        continue;
    }
    $e = @iconv('UTF-8', 'GB18030', mb_chr($u, 'UTF-8'));
    if (isset($two[$u])) {
        $k = $two[$u];
        $want = chr(0x81 + intdiv($k, 190)) . chr(($k % 190) < 0x3F ? 0x40 + $k % 190 : 0x41 + $k % 190);
    } else {
        $i = $four[$u] ?? -1;
        $want = $i < 0 ? false : chr(0x81 + intdiv($i, 12600)) . chr(0x30 + intdiv($i % 12600, 1260))
            . chr(0x81 + intdiv($i % 1260, 10)) . chr(0x30 + $i % 10);
    }
    if ($e !== $want) {
        fwrite(STDERR, sprintf("U+%04X encodes as %s, the tables say %s\n", $u,
            $e === false ? 'nothing' : bin2hex($e), $want === false ? 'nothing' : bin2hex($want)));
        exit(1);
    }
}
ksort($over);
$byCp = range(0, count($runs) - 1);
usort($byCp, fn($a, $b) => $runs[$a][1] <=> $runs[$b][1]);
$h = "/**\n" . $spdx
   . " *\n"
   . " * What glibc's GB18030 adds to GBK. GENERATED -- do not hand-edit;\n"
   . " * re-cut it with `XDEBUG_MODE=off php build-aux/gen_gb18030.php`.\n"
   . " *\n"
   . " * aGb18030Over: the two-byte cells (GBK index) whose character is not GBK's\n"
   . " * or the private-use reading of a GBK hole, ordered by cell, with the code\n"
   . " * point each carries. aGb18030Run: the four-byte BMP sequences as runs of\n"
   . " * linear index / first code point / length, in index order; aGb18030RunByCp\n"
   . " * orders the same runs by code point.\n"
   . " */\n"
   . "#define PH7_GB18030_NOVER  " . count($over) . "\n"
   . "#define PH7_GB18030_NRUN   " . count($runs) . "\n\n"
   . "static const sxu16 aGb18030OverCell[PH7_GB18030_NOVER] = {\n\t"
   . implode(',', array_keys($over)) . "\n};\n"
   . "static const sxu32 aGb18030OverCp[PH7_GB18030_NOVER] = {\n\t"
   . implode(',', array_map(fn($u) => sprintf('0x%X', $u), array_values($over))) . "\n};\n"
   . "static const sxu16 aGb18030Run[PH7_GB18030_NRUN * 3] = {\n";
foreach ($runs as $r) {
    $h .= sprintf("\t%d,0x%04X,%d,\n", $r[0], $r[1], $r[2]);
}
$h .= "};\nstatic const unsigned char aGb18030RunByCp[PH7_GB18030_NRUN] = {\n\t"
    . implode(',', $byCp) . "\n};\n";
if (count($runs) > 255) {
    fwrite(STDERR, "more runs than a byte can index\n");
    exit(1);
}
file_put_contents($out, $h);
fprintf(STDOUT, "%s: %d overrides, %d runs\n", $out, count($over), count($runs));
