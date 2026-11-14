<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_mb_sjismac.h -- php's SJIS-mac (MacJapanese).
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_mb_sjismac.php [<out-header>]
 *
 * Everything is asked of the running php: what each two-byte cell decodes to
 * (one character, or up to five: Apple's private-use transcoding hints and
 * suffixes), what each character alone is written as, which character and
 * suffix php writes as one cell, the fallback a base gets mid-string, and the
 * hint sequences in the order php's encoder tries them.
 */
$out = $argv[1] ?? __DIR__ . '/../src/ph7/builtin_mb_sjismac.h';
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));
$E = 'SJIS-mac';
$MARK = 0x10FFFD;
$leads = array_merge(range(0x81, 0x9F), range(0xE0, 0xED));
$cps = function ($b) { $u = unpack('N*', $b); return $u ? array_values($u) : []; };

/* 1. decode: lead x trail */
mb_substitute_character($MARK);
$dec = []; $side = [];
foreach ($leads as $li => $lead) {
    for ($t = 0; $t <= 0xFF; $t++) {
        $s = chr($lead) . chr($t);
        $a = $cps(mb_convert_encoding($s, 'UTF-32BE', $E));
        $bad = $a === [$MARK];
        if ($t < 0x40 || $t > 0xFC) {
            if (!$bad) { fwrite(STDERR, "trail outside 40..FC decodes: " . bin2hex($s) . "\n"); exit(1); }
            continue;
        }
        if (in_array($MARK, $a, true) && !$bad) { fwrite(STDERR, "cell partly bad: " . bin2hex($s) . "\n"); exit(1); }
        if (mb_strlen($s . 'A', $E) !== count($a) + 1) { fwrite(STDERR, "cell length: " . bin2hex($s) . "\n"); exit(1); }
        $idx = $li * 189 + $t - 0x40;
        if ($bad) { $dec[$idx] = 0; continue; }
        if (count($a) === 1) { $dec[$idx] = $a[0]; } else { $dec[$idx] = 0; $side[$idx] = $a; }
        if (max($a) > 0xFFFF) { fwrite(STDERR, "past the BMP: " . bin2hex($s) . "\n"); exit(1); }
    }
}

/* 2. one character alone, at the end ("long" names an error) */
mb_substitute_character('long');
$enc = [];
for ($c = 0; $c <= 0xFFFF; $c++) {
    if ($c >= 0xD800 && $c <= 0xDFFF) continue;
    $b = mb_convert_encoding(mb_chr($c, 'UTF-8'), $E, 'UTF-8');
    if (strlen($b) > 2) continue;
    $enc[$c] = $b;
}
foreach ([0x10000, 0x20089, 0x10FFFF] as $c) {
    if (strlen(mb_convert_encoding(mb_chr($c, 'UTF-8'), $E, 'UTF-8')) <= 2) { fwrite(STDERR, "past the BMP encodes\n"); exit(1); }
}

/* 3. a base and its suffix written as one cell, and the base's fallback */
$suffixes = [0xF87A, 0x20DD, 0xF87F, 0xF87E];
$sf = [];
$bases = [];
for ($c = 0x2000; $c <= 0xFFFF; $c++) {
    if ($c >= 0xD800 && $c <= 0xDFFF) continue;
    foreach ($suffixes as $x) {
        $b = mb_convert_encoding(mb_chr($c, 'UTF-8') . mb_chr($x, 'UTF-8'), $E, 'UTF-8');
        $sep = mb_convert_encoding(mb_chr($c, 'UTF-8'), $E, 'UTF-8') . mb_convert_encoding(mb_chr($x, 'UTF-8'), $E, 'UTF-8');
        if ($b !== $sep) { $sf[] = [$c, $x, $b]; $bases[$c] = 1; }
    }
}
$fb = [];
foreach (array_keys($bases) as $c) {
    $m = mb_convert_encoding(mb_chr($c, 'UTF-8') . 'A', $E, 'UTF-8');
    if (substr($m, -1) !== 'A') { fwrite(STDERR, sprintf("U+%04X mid-string\n", $c)); exit(1); }
    $m = substr($m, 0, -1);
    $fb[$c] = strlen($m) === 1 ? ord($m) : (strlen($m) === 2 ? (ord($m[0]) << 8 | ord($m[1])) : -1);
    if ($fb[$c] < 0) { fwrite(STDERR, sprintf("U+%04X fallback %s\n", $c, bin2hex($m))); exit(1); }
    $end = mb_convert_encoding(mb_chr($c, 'UTF-8'), $E, 'UTF-8');
    $want = $fb[$c] ? chr($fb[$c] >> 8) . chr($fb[$c] & 0xFF) : sprintf('U+%04X', $c);
    if ($end !== $want) { fwrite(STDERR, sprintf("U+%04X at the end: %s\n", $c, bin2hex($end))); exit(1); }
}
foreach ($sf as [$c, $x, $b]) {
    if (strlen($b) < 1 || strlen($b) > 2) { fwrite(STDERR, "suffix cell size\n"); exit(1); }
}

/* 4. hint sequences: the cells that decode to one, in cell order */
$hint = [];
ksort($side);
foreach ($side as $idx => $a) {
    if ($a[0] < 0xF860 || $a[0] > 0xF862) continue;
    if (count($a) !== [0xF860 => 3, 0xF861 => 4, 0xF862 => 5][$a[0]]) { fwrite(STDERR, "hint width\n"); exit(1); }
    $lead = $leads[intdiv($idx, 189)]; $bytes = $lead << 8 | (0x40 + $idx % 189);
    $hint[] = [$bytes, $a];
}
/* the ones php writes back as their cell */
$u8 = function ($a) { return implode('', array_map(fn($c) => mb_chr($c, 'UTF-8'), $a)); };
$nok = 0;
foreach ($hint as [$bytes, $a]) { if (mb_convert_encoding($u8($a), $E, 'UTF-8') !== chr($bytes >> 8) . chr($bytes & 0xFF)) $nok++; }
/* every other multi cell must be a base and its suffix */
foreach ($side as $idx => $a) {
    if ($a[0] >= 0xF860 && $a[0] <= 0xF862) continue;
    if (count($a) !== 2 || !in_array($a[1], $suffixes, true)) { fwrite(STDERR, "multi cell $idx\n"); exit(1); }
}
/* single bytes the decoder reads as two characters */
$sb = $cps(mb_convert_encoding("\xFF", 'UTF-32BE', $E));

$h = "/**\n" . $spdx . " *\n"
   . " * php's SJIS-mac (MacJapanese). GENERATED -- do not hand-edit; re-cut it with\n"
   . " * `XDEBUG_MODE=off php build-aux/gen_mb_sjismac.php`.\n"
   . " *\n"
   . " * aMbMacDec[lead * 189 + trail - 0x40] (leads 0x81..0x9F then 0xE0..0xED): the\n"
   . " * cell's one character, 0 for none or a SIDE cell. aMbMacSide: cell, count, up to\n"
   . " * five characters. aMbMacEnc: a character alone and its bytes (one byte below\n"
   . " * 0x100), by character. aMbMacSf: base, suffix, the cell they are written as.\n"
   . " * aMbMacFb: base and its fallback mid-string (0: php writes a NUL byte there).\n"
   . " * aMbMacHint: cell, count, the hint sequence -- in the order php tries them.\n"
   . " */\n";
$h .= sprintf("#define PH7_MB_MAC_NSIDE %d\n#define PH7_MB_MAC_NENC  %d\n#define PH7_MB_MAC_NSF   %d\n#define PH7_MB_MAC_NFB   %d\n#define PH7_MB_MAC_NHINT %d\n\n",
    count($side), count($enc), count($sf), count($fb), count($hint));
$rows = function ($vals, $per) { $o = ''; foreach (array_chunk($vals, $per) as $ch) $o .= "\t" . implode(',', $ch) . ",\n"; return $o; };
$hex = fn($v) => sprintf('0x%04X', $v);
ksort($dec);
$h .= "static const sxu16 aMbMacDec[45 * 189] = {\n" . $rows(array_map($hex, array_values($dec)), 16) . "};\n";
$v = []; foreach ($side as $idx => $a) { $v[] = $idx; $v[] = count($a); for ($k = 0; $k < 5; $k++) $v[] = $a[$k] ?? 0; }
$h .= "static const sxu16 aMbMacSide[PH7_MB_MAC_NSIDE * 7] = {\n" . $rows(array_map($hex, $v), 14) . "};\n";
$v = []; foreach ($enc as $c => $b) { $v[] = $c; $v[] = strlen($b) === 1 ? ord($b) : (ord($b[0]) << 8 | ord($b[1])); }
$h .= "static const sxu16 aMbMacEnc[PH7_MB_MAC_NENC * 2] = {\n" . $rows(array_map($hex, $v), 16) . "};\n";
$v = []; foreach ($sf as [$c, $x, $b]) { $v[] = $c; $v[] = $x; $v[] = strlen($b) === 1 ? ord($b) : (ord($b[0]) << 8 | ord($b[1])); }
$h .= "static const sxu16 aMbMacSf[PH7_MB_MAC_NSF * 3] = {\n" . $rows(array_map($hex, $v), 12) . "};\n";
$v = []; foreach ($fb as $c => $s) { $v[] = $c; $v[] = $s; }
$h .= "static const sxu16 aMbMacFb[PH7_MB_MAC_NFB * 2] = {\n" . $rows(array_map($hex, $v), 16) . "};\n";
$v = []; foreach ($hint as [$bytes, $a]) { $v[] = $bytes; $v[] = count($a); for ($k = 0; $k < 5; $k++) $v[] = $a[$k] ?? 0; }
$h .= "static const sxu16 aMbMacHint[PH7_MB_MAC_NHINT * 7] = {\n" . $rows(array_map($hex, $v), 14) . "};\n";
file_put_contents($out, $h);
fprintf(STDERR, "side %d enc %d sf %d (bases %d, NUL fallbacks %d) hints %d (%d not written back) FF=%s\n",
    count($side), count($enc), count($sf), count($fb), count(array_filter($fb, fn($s) => $s === 0)), count($hint), $nok, implode(',', array_map('dechex', $sb)));
