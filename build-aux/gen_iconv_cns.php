<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_iconv_cns.h -- the CNS 11643 planes 1 and 2 glibc's
 * ISO-2022-CN reads and writes.
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_iconv_cns.php [<out-header>]
 *
 * Asked of the running php's iconv(): each plane-1 cell (behind `ESC $ ) G`
 * and SO) and plane-2 cell (behind `ESC N`); each plane writes a character in
 * the first cell reading it, checked against what ISO-2022-CN writes alone and
 * after a plane-1 character.
 * GB 2312 itself is EUC-CN's, checked here cell for cell.
 */
$out = $argv[1] ?? __DIR__ . '/../src/ph7/builtin_iconv_cns.h';
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));
$E = 'ISO-2022-CN';
$cp1 = function ($b) { if ($b === false || $b === '') return 0; $u = unpack('N*', $b); return count($u) === 1 ? $u[1] : -1; };
$p = [1 => [], 2 => []];
for ($r = 0x21; $r <= 0x7E; $r++) for ($c = 0x21; $c <= 0x7E; $c++) {
    $i = ($r - 0x21) * 94 + ($c - 0x21);
    $a = $cp1(@iconv($E, 'UTF-32BE', "\x1b\$)G\x0e" . chr($r) . chr($c) . "\x0f"));
    $b = $cp1(@iconv($E, 'UTF-32BE', "\x1b\$*H\x1bN" . chr($r) . chr($c)));
    if ($a < 0 || $b < 0 || $a > 0xFFFF || $b > 0xFFFF) { fprintf(STDERR, "cell %02X%02X\n", $r, $c); exit(1); }
    $p[1][$i] = $a; $p[2][$i] = $b;
    $g = $cp1(@iconv($E, 'UTF-32BE', "\x1b\$)A\x0e" . chr($r) . chr($c) . "\x0f"));
    $ge = $cp1(@iconv('EUC-CN', 'UTF-32BE', chr($r | 0x80) . chr($c | 0x80)));
    if ($g !== $ge) { fprintf(STDERR, "GB 2312 %02X%02X differs from EUC-CN\n", $r, $c); exit(1); }
}
/* each plane's own writing: the first cell reading a character, per plane --
 * glibc's writer tries the current SO set first, then plane 2, then the other
 * SO set, so a character GB 2312 holds is still written from plane 1 there */
$enc = [];
foreach ([1, 2] as $pl) {
    $seen = [];
    foreach ($p[$pl] as $i => $u) {
        if ($u && !isset($seen[$u])) { $seen[$u] = 1; $enc[] = [$u, $pl << 16 | (0x21 + intdiv($i, 94)) << 8 | (0x21 + $i % 94)]; }
    }
}
usort($enc, fn($a, $b) => $a[0] <=> $b[0] ?: $a[1] <=> $b[1]);
/* checked: alone (GB 2312 first, then plane 1, then plane 2) and after a
 * plane-1-only character (plane 1 first) */
$byCp = []; foreach ($enc as [$u, $w]) $byCp[$u][$w >> 16] = $w;
$c1only = null; foreach ($byCp as $u => $pls) { if (isset($pls[1]) && @iconv('UTF-8', 'EUC-CN', mb_chr($u, 'UTF-8')) === false) { $c1only = $u; break; } }
$cell = function ($o) { return ord($o[0]) << 8 | ord($o[1]); };
foreach ($byCp as $u => $pls) {
    $ch = mb_chr($u, 'UTF-8');
    $gb = @iconv('UTF-8', 'EUC-CN', $ch) !== false;
    $o = @iconv('UTF-8', $E, $ch);
    if (!$gb) {
        $want = isset($pls[1]) ? "\x1b\$)G\x0e" . chr(($pls[1] >> 8) & 0xFF) . chr($pls[1] & 0xFF) . "\x0f"
                               : "\x1b\$*H\x1bN" . chr(($pls[2] >> 8) & 0xFF) . chr($pls[2] & 0xFF) . "\x0f";
        if ($o !== $want) { fprintf(STDERR, "U+%04X alone writes %s\n", $u, bin2hex((string)$o)); exit(1); }
    }
    if (isset($pls[1])) {
        $o = @iconv('UTF-8', $E, mb_chr($c1only, 'UTF-8') . $ch);
        $pre = "\x1b\$)G\x0e" . chr(($byCp[$c1only][1] >> 8) & 0xFF) . chr($byCp[$c1only][1] & 0xFF);
        if ($o !== $pre . chr(($pls[1] >> 8) & 0xFF) . chr($pls[1] & 0xFF) . "\x0f") { fprintf(STDERR, "U+%04X after plane 1 writes %s\n", $u, bin2hex((string)$o)); exit(1); }
    }
}
foreach ([0x10000, 0x20000] as $u) if (@iconv('UTF-8', $E, mb_chr($u, 'UTF-8')) !== false) { fprintf(STDERR, "past the BMP\n"); exit(1); }
$rows = function ($vals, $per) { $o = ''; foreach (array_chunk($vals, $per) as $ch) $o .= "\t" . implode(',', $ch) . ",\n"; return $o; };
$hex = fn($v) => sprintf('0x%04X', $v);
$h = "/**\n" . $spdx . " *\n"
   . " * glibc's CNS 11643 planes 1 and 2 for ISO-2022-CN. GENERATED -- do not\n"
   . " * hand-edit; re-cut it with `XDEBUG_MODE=off php build-aux/gen_iconv_cns.php`.\n"
   . " *\n"
   . " * aIcvCns1/aIcvCns2[(row - 0x21) * 94 + cell - 0x21]: the cell's character, 0\n"
   . " * for none. aIcvCnsEnc: each character a plane holds and plane << 16 | the\n"
   . " * first cell reading it there, by character then plane.\n"
   . " */\n";
foreach ([1, 2] as $pl) { ksort($p[$pl]); $h .= "static const sxu16 aIcvCns$pl" . "[94 * 94] = {\n" . $rows(array_map($hex, array_values($p[$pl])), 16) . "};\n"; }
$v = []; foreach ($enc as [$u, $w]) { $v[] = $u; $v[] = $w; }
$h .= sprintf("#define PH7_ICV_CNS_NENC %d\n", count($enc)) . "static const sxu32 aIcvCnsEnc[PH7_ICV_CNS_NENC * 2] = {\n" . $rows(array_map(fn($x) => sprintf('0x%X', $x), $v), 12) . "};\n";
file_put_contents($out, $h);
fprintf(STDERR, "plane 1 %d, plane 2 %d cells; %d entries\n", count(array_filter($p[1])), count(array_filter($p[2])), count($enc));
