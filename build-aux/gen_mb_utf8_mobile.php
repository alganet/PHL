<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_mb_utf8_mobile.h -- php's four UTF-8-Mobile sets
 * (DOCOMO, KDDI-A, KDDI-B, SOFTBANK) as their differences from UTF-8.
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_mb_utf8_mobile.php [<out-header>]
 *
 * Asked of the running php: each private-use character a set reads as
 * something else (an emoji, a keycap's two characters, a flag's two regional
 * indicators, or U+0000 for a cell it has no emoji for), each character it
 * writes as a private-use one, and the keycap and flag characters it writes
 * back from two.
 */
$out = $argv[1] ?? __DIR__ . '/../src/ph7/builtin_mb_utf8_mobile.h';
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));
$cps = function ($b) { $u = unpack('N*', $b); return $u ? array_values($u) : []; };
$u8 = function ($a) { return implode('', array_map(fn($c) => mb_chr($c, 'UTF-8'), $a)); };
$h = "/**\n" . $spdx . " *\n"
   . " * php's UTF-8-Mobile sets as differences from UTF-8. GENERATED -- do not\n"
   . " * hand-edit; re-cut it with `XDEBUG_MODE=off php build-aux/gen_mb_utf8_mobile.php`.\n"
   . " *\n"
   . " * aMbU8mDec*: a private-use character, count, the two characters it reads as\n"
   . " * (count 1 and 0: U+0000) -- by character. aMbU8mEnc*: a character and the\n"
   . " * private-use one written for it, by character. aMbU8mKey*: what '#' and\n"
   . " * '0'..'9' followed by U+20E3 are written as. aMbU8mFlag*: two regional\n"
   . " * indicators and what they are written as.\n"
   . " */\n";
$rows = function ($vals, $per) { $o = ''; foreach (array_chunk($vals, $per) as $ch) $o .= "\t" . implode(',', $ch) . ",\n"; return $o; };
$hex = fn($v) => sprintf('0x%X', $v);
$sum = '';
foreach (['DOCOMO' => 'Docomo', 'KDDI-A' => 'KddiA', 'KDDI-B' => 'KddiB', 'SOFTBANK' => 'Sb'] as $vn => $V) {
    $E = "UTF-8-Mobile#$vn";
    mb_substitute_character(0x10FFFD);
    $dec = []; $key = []; $flag = [];
    for ($c = 0xE000; $c <= 0xF8FF; $c++) {
        $a = $cps(mb_convert_encoding(mb_chr($c, 'UTF-8'), 'UTF-32BE', $E));
        if ($a === [$c]) continue;
        if (count($a) > 2 || in_array(0x10FFFD, $a, true)) { fwrite(STDERR, sprintf("$E U+%X\n", $c)); exit(1); }
        $dec[$c] = [count($a), $a[0], $a[1] ?? 0];
        if (count($a) === 2) {
            if ($a[1] === 0x20E3) { $key[$a[0] === 0x23 ? 0 : $a[0] - 0x30 + 1] = $c; }
            elseif ($a[0] >= 0x1F1E6 && $a[0] <= 0x1F1FF && $a[1] >= 0x1F1E6 && $a[1] <= 0x1F1FF) { $flag[] = [$a[0], $a[1], $c]; }
            else { fwrite(STDERR, "$E two\n"); exit(1); }
        }
    }
    if (count($key) !== 11) { fwrite(STDERR, "$E keycaps\n"); exit(1); }
    ksort($key);
    foreach ($key as $k => $c) { $d = $k ? 0x30 + $k - 1 : 0x23; if (mb_convert_encoding($u8([$d, 0x20E3]), $E, 'UTF-8') !== mb_chr($c, 'UTF-8')) { fwrite(STDERR, "$E keycap $k\n"); exit(1); } }
    foreach ($flag as [$p, $q, $c]) { if (mb_convert_encoding($u8([$p, $q]), $E, 'UTF-8') !== mb_chr($c, 'UTF-8')) { fwrite(STDERR, "$E flag\n"); exit(1); } }
    mb_substitute_character('none');
    for ($p = 0x1F1E6; $p <= 0x1F1FF; $p++) for ($q = 0x1F1E6; $q <= 0x1F1FF; $q++) {
        $got = mb_convert_encoding($u8([$p, $q]), $E, 'UTF-8');
        $known = array_filter($flag, fn($f) => $f[0] === $p && $f[1] === $q);
        if (!$known && $got !== '' && $got !== $u8([$p, $q]) && $got !== mb_chr($q, 'UTF-8') && $got !== mb_chr($p, 'UTF-8')) { fwrite(STDERR, sprintf("$E pair %X %X %s\n", $p, $q, bin2hex($got))); exit(1); }
    }
    $enc = [];
    foreach ([[0, 0xFFFF], [0x10000, 0x1FFFF], [0xF0000, 0xFFFFF]] as [$x, $y]) {
        for ($c = $x; $c <= $y; $c++) {
            if ($c >= 0xD800 && $c <= 0xDFFF) continue;
            $u = mb_chr($c, 'UTF-8');
            $a = mb_convert_encoding($u, $E, 'UTF-8');
            if ($a === $u) continue;
            if ($c >= 0x1F1E6 && $c <= 0x1F1FF && $a === '') continue;   /* a lone indicator: the writer's error */
            $w = $cps(mb_convert_encoding($a, 'UTF-32BE', 'UTF-8'));
            if (count($w) !== 1) { fwrite(STDERR, sprintf("$E U+%X is %s\n", $c, bin2hex($a))); exit(1); }
            $enc[$c] = $w[0];
        }
    }
    ksort($dec); ksort($enc);
    $v = []; foreach ($dec as $c => $r) { $v[] = $c; $v[] = $r[0]; $v[] = $r[1]; $v[] = $r[2]; }
    $h .= sprintf("#define PH7_MB_U8M_NDEC_%s %d\n", strtoupper($V), count($dec));
    $h .= "static const sxu32 aMbU8mDec$V" . "[" . count($dec) . " * 4] = {\n" . $rows(array_map($hex, $v), 12) . "};\n";
    $v = []; foreach ($enc as $c => $w) { $v[] = $c; $v[] = $w; }
    $h .= sprintf("#define PH7_MB_U8M_NENC_%s %d\n", strtoupper($V), count($enc));
    $h .= "static const sxu32 aMbU8mEnc$V" . "[" . count($enc) . " * 2] = {\n" . $rows(array_map($hex, $v), 12) . "};\n";
    $h .= "static const sxu16 aMbU8mKey$V" . "[11] = { " . implode(',', array_map($hex, $key)) . " };\n";
    $v = []; foreach ($flag as [$p, $q, $c]) { $v[] = $p; $v[] = $q; $v[] = $c; }
    $h .= sprintf("#define PH7_MB_U8M_NFLAG_%s %d\n", strtoupper($V), count($flag));
    if ($flag) $h .= "static const sxu32 aMbU8mFlag$V" . "[" . count($flag) . " * 3] = {\n" . $rows(array_map($hex, $v), 12) . "};\n";
    $sum .= sprintf("%s: dec %d (nul %d) enc %d flags %d; ", $vn, count($dec), count(array_filter($dec, fn($r) => $r[1] === 0)), count($enc), count($flag));
}
file_put_contents($out, $h);
fprintf(STDERR, "%s\n", $sum);
