<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_iconv_hkscs.h -- glibc's BIG5-HKSCS as iconv() runs
 * it, as differences from glibc's BIG5.
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_iconv_hkscs.php [<out-header>]
 *
 * Asked of the running php's iconv(): what each byte alone is (a character, a
 * lead, or refused), what each pair is -- a character, two characters, or
 * refused one or two bytes long (as //IGNORE steps over it) -- where that
 * differs from BIG5's, and each character written differently from BIG5.
 */
$out = $argv[1] ?? __DIR__ . '/../src/ph7/builtin_iconv_hkscs.h';
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));
$msg = '';
set_error_handler(function ($no, $str) use (&$msg) { $msg = $str; return true; });
$dec = function ($cs, $s) use (&$msg) { $msg = ''; $r = iconv($cs, 'UTF-32BE', $s); return $r === false ? (strpos($msg, 'incomplete') !== false ? 'I' : 'X') : $r; };
$ign = function ($cs, $s) { return (string)@iconv($cs, 'UTF-32BE//IGNORE', $s); };
$cps = function ($r) { $u = unpack('N*', $r); return $u ? array_values($u) : []; };
/* a byte alone: its character, 'L' a lead, 'E' refused */
$single = function ($cs, $b) use ($dec, $cps) { $r = $dec($cs, chr($b)); return $r === 'I' ? 'L' : ($r === 'X' ? 'E' : $cps($r)[0]); };
/* a pair: [cp] or [cp1,cp2], 'R1' or 'R2' (refused, stepped one or two), 'S' (the lead is no lead) */
$pair = function ($cs, $l, $t) use ($dec, $ign, $cps, $single) {
    if ($single($cs, $l) !== 'L') return 'S';
    $s = chr($l) . chr($t);
    $r = $dec($cs, $s);
    if ($r !== 'X' && $r !== 'I') return $cps($r);
    $g = $ign($cs, $s . 'A');
    if (strpos($g, "\0\0\xFF\xFD") !== false) { fprintf(STDERR, "U+FFFD for %s in %s\n", bin2hex($s), $cs); exit(1); }
    $g1 = $ign($cs, chr($t) . 'A');
    if ($g === "\0\0\0A" && $g1 !== "\0\0\0A") return 'R2';
    if ($g === $g1) return $g === "\0\0\0A" ? 'R?' : 'R1';
    fprintf(STDERR, "pair %s in %s: %s / %s\n", bin2hex($s), $cs, bin2hex($g), bin2hex($g1)); exit(1);
};
$sb = []; for ($b = 0; $b <= 0xFF; $b++) $sb[$b] = $single('BIG5-HKSCS', $b);
$pairs = []; $nm = 0;
for ($l = 0x80; $l <= 0xFF; $l++) {
    if ($sb[$l] !== 'L') continue;
    for ($t = 0; $t <= 0xFF; $t++) {
        $a = $pair('BIG5-HKSCS', $l, $t);
        $b = $pair('BIG5', $l, $t);
        if ($a === 'R?') continue;        /* refused either way, the same answer */
        if ($a === $b || ($b === 'S' && $a === 'R1')) continue;
        if (is_array($a) && count($a) === 2) $nm++;
        $pairs[$l << 8 | $t] = $a;
    }
}
/* one character, against BIG5 */
$enc = [];
foreach ([[0, 0xFFFF], [0x10000, 0x2FFFF]] as [$x, $y]) {
    for ($c = $x; $c <= $y; $c++) {
        if ($c >= 0xD800 && $c <= 0xDFFF) continue;
        $u = mb_chr($c, 'UTF-8');
        $a = @iconv('UTF-8', 'BIG5-HKSCS', $u);
        $b = @iconv('UTF-8', 'BIG5', $u);
        if ($a === $b) continue;
        if ($a !== false && strlen($a) > 2) { fprintf(STDERR, "U+%04X writes %s\n", $c, bin2hex($a)); exit(1); }
        $enc[$c] = $a === false ? 0xFFFF : (strlen($a) === 1 ? ord($a) : (ord($a[0]) << 8 | ord($a[1])));
    }
}
$rows = function ($vals, $per) { $o = ''; foreach (array_chunk($vals, $per) as $ch) $o .= "\t" . implode(',', $ch) . ",\n"; return $o; };
$hex = fn($v) => sprintf('0x%X', $v);
$sbv = array_map(fn($v) => $v === 'L' ? 0xFFFE : ($v === 'E' ? 0xFFFF : $v), $sb);
/* a pair's value: a character, 0 refused two long, 1 refused one long, 0x80000000 | n a two-character cell */
$multi = []; $v = [];
ksort($pairs);
foreach ($pairs as $k => $a) {
    if ($a === 'R2') $w = 0; elseif ($a === 'R1' || $a === 'S') $w = 1;
    elseif (count($a) === 2) { $w = 0x80000000 | count($multi); $multi[] = $a; }
    else $w = $a[0];
    $v[] = $k; $v[] = $w;
}
$h = "/**\n" . $spdx . " *\n"
   . " * glibc's BIG5-HKSCS. GENERATED -- do not hand-edit; re-cut it with\n"
   . " * `XDEBUG_MODE=off php build-aux/gen_iconv_hkscs.php`.\n"
   . " *\n"
   . " * aIcvHkSb: each byte alone (0xFFFE: a lead, 0xFFFF: refused). aIcvHkPair:\n"
   . " * lead << 8 | trail and what it is where BIG5's differs -- a character, 0\n"
   . " * refused two bytes long, 1 refused one long, 0x80000000 | n the two\n"
   . " * characters of aIcvHkMulti[n]. aIcvHkEnc: a character and its bytes\n"
   . " * (0xFFFF: refused) where they differ from BIG5's.\n"
   . " */\n";
$h .= "static const sxu16 aIcvHkSb[256] = {\n" . $rows(array_map($hex, $sbv), 16) . "};\n";
$h .= sprintf("#define PH7_ICV_HK_NPAIR %d\n", count($pairs)) . "static const sxu32 aIcvHkPair[PH7_ICV_HK_NPAIR * 2] = {\n" . $rows(array_map($hex, $v), 12) . "};\n";
$v = []; foreach ($multi as $a) { $v[] = $a[0]; $v[] = $a[1]; }
$h .= sprintf("#define PH7_ICV_HK_NMULTI %d\n", count($multi)) . "static const sxu32 aIcvHkMulti[PH7_ICV_HK_NMULTI * 2] = { " . implode(',', array_map($hex, $v)) . " };\n";
ksort($enc);
$v = []; foreach ($enc as $c => $b) { $v[] = $c; $v[] = $b; }
$h .= sprintf("#define PH7_ICV_HK_NENC %d\n", count($enc)) . "static const sxu32 aIcvHkEnc[PH7_ICV_HK_NENC * 2] = {\n" . $rows(array_map($hex, $v), 12) . "};\n";
file_put_contents($out, $h);
$dif = []; for ($b = 0; $b <= 0xFF; $b++) { $o = $single('BIG5', $b); if ($o !== $sb[$b]) $dif[] = sprintf('%02X:%s/%s', $b, is_int($sb[$b]) ? dechex($sb[$b]) : $sb[$b], is_int($o) ? dechex($o) : $o); }
fprintf(STDERR, "pairs %d (two-character %d) enc %d; bytes unlike BIG5: %s\n", count($pairs), $nm, count($enc), implode(' ', $dif));
