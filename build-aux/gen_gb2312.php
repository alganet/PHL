<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_gb2312.h -- the GB 2312 <-> Unicode mapping table,
 * the code set EUC-CN puts in its high-bit pairs.
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_gb2312.php [<out-header>]
 *
 * Cut from the oracle like builtin_jis.h: every one of the 94x94 cells is
 * handed to php's iconv() (the C library's table) and to mb_convert_encoding()
 * (mbstring's), framed as EUC-CN's `rr cc` with the high bits set. The two agree
 * on every cell, and the generator stops if any disagrees. The mapping is a
 * bijection, so the reverse direction is the forward table inverted, shipped as
 * an index sorted by code point.
 */

$out = $argv[1] ?? (__DIR__ . '/../src/ph7/builtin_gb2312.h');
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));

if (!function_exists('iconv') || !function_exists('mb_convert_encoding')) {
    fwrite(STDERR, "need both iconv and mbstring to cut this table\n");
    exit(1);
}
const KNOWN_DISAGREE = [];
/* mbstring writes one substitute per BYTE of an unassigned pair: with none,
 * an unassigned cell answers the empty string, as iconv's failure does */
mb_substitute_character('none');

$fwd = [];
$disagree = [];
for ($r = 0x21; $r <= 0x7E; $r++) {
    for ($c = 0x21; $c <= 0x7E; $c++) {
        $s = chr($r | 0x80) . chr($c | 0x80);
        $a = @iconv('EUC-CN', 'UTF-8', $s);
        $b = @mb_convert_encoding($s, 'UTF-8', 'EUC-CN');
        $ua = ($a === false || $a === '') ? null : mb_ord($a, 'UTF-8');
        $ub = ($b === false || $b === '' || $b === "\u{FFFD}" || $b === '?')
            ? null : mb_ord($b, 'UTF-8');
        if ($ua !== $ub && !in_array(($r << 8) | $c, KNOWN_DISAGREE, true)) {
            $disagree[] = sprintf('%02X%02X: iconv=%s mbstring=%s', $r, $c,
                $ua === null ? '-' : sprintf('U+%04X', $ua),
                $ub === null ? '-' : sprintf('U+%04X', $ub));
            continue;
        }
        if ($ua === null) {
            continue;
        }
        if ($ua > 0xFFFF) {
            fwrite(STDERR, sprintf("cell %02X%02X is U+%04X, outside the BMP\n", $r, $c, $ua));
            exit(1);
        }
        $fwd[($r - 0x21) * 94 + ($c - 0x21)] = $ua;
    }
}
if ($disagree) {
    fwrite(STDERR, "php's two faces disagree on " . count($disagree) . " cells:\n  "
        . implode("\n  ", array_slice($disagree, 0, 20)) . "\n");
    exit(1);
}
$rev = [];
foreach ($fwd as $k => $u) {
    if (isset($rev[$u])) {
        fwrite(STDERR, sprintf("U+%04X is the target of two cells (%d and %d)\n", $u, $rev[$u], $k));
        exit(1);
    }
    $rev[$u] = $k;
}
ksort($rev);

$n = count($fwd);
$h = "/**\n" . $spdx
   . " *\n"
   . " * The GB 2312 <-> Unicode mapping table. GENERATED -- do not hand-edit;\n"
   . " * re-cut it with `XDEBUG_MODE=off php build-aux/gen_gb2312.php`.\n"
   . " *\n"
   . " * aGb2312Uni is indexed by (row-0x21)*94 + (cell-0x21) and holds the code\n"
   . " * point a cell stands for, or 0; aGb2312Rev is the assigned cells as indices\n"
   . " * into it, ordered by code point. Cut from php's iconv() and mbstring, which\n"
   . " * agree on every cell.\n"
   . " */\n"
   . "#define PH7_GB2312_COUNT  " . $n . "\n\n"
   . "static const sxu16 aGb2312Uni[94 * 94] = {\n";
$row = [];
for ($i = 0; $i < 94 * 94; $i++) {
    $row[] = sprintf('0x%04X', $fwd[$i] ?? 0);
    if (count($row) === 12) { $h .= "\t" . implode(',', $row) . ",\n"; $row = []; }
}
if ($row) { $h .= "\t" . implode(',', $row) . ",\n"; }
$h .= "};\n\nstatic const sxu16 aGb2312Rev[PH7_GB2312_COUNT] = {\n";
$row = [];
foreach ($rev as $u => $k) {
    $row[] = (string)$k;
    if (count($row) === 16) { $h .= "\t" . implode(',', $row) . ",\n"; $row = []; }
}
if ($row) { $h .= "\t" . implode(',', $row) . ",\n"; }
$h .= "};\n";
file_put_contents($out, $h);
fprintf(STDOUT, "%s: %d cells\n", $out, $n);
