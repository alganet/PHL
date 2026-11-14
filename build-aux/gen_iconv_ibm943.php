<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_iconv_ibm943.h -- glibc's IBM943 as iconv() runs it,
 * as differences from glibc's CP932.
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_iconv_ibm943.php [<out-header>]
 *
 * Asked of the running php's iconv(): what each byte alone is (a character, a
 * lead, or refused), each pair that reads differently from CP932's (or is
 * refused where CP932's is not), and each character written differently.
 * Checked against the grammar the decoder assumes: a refused pair is skipped
 * whole under //IGNORE, a refused single byte alone.
 */
$out = $argv[1] ?? __DIR__ . '/../src/ph7/builtin_iconv_ibm943.h';
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));
$msg = '';
set_error_handler(function ($no, $str) use (&$msg) { $msg = $str; return true; });
$dec = function ($cs, $s) use (&$msg) { $msg = ''; $r = iconv($cs, 'UTF-32BE', $s); return $r === false ? (strpos($msg, 'incomplete') !== false ? 'I' : 'X') : $r; };
$cp1 = function ($r) { $u = unpack('N*', $r); return $u ? array_values($u) : []; };
/* single bytes */
$sb = [];
for ($b = 0; $b <= 0xFF; $b++) {
    $r = $dec('IBM943', chr($b));
    $sb[$b] = $r === 'I' ? 'L' : ($r === 'X' ? 'E' : $cp1($r)[0]);
}
foreach ($sb as $b => $v) {
    $c = $dec('CP932', chr($b));
    $c = $c === 'I' ? 'L' : ($c === 'X' ? 'E' : $cp1($c)[0]);
    if ($v !== $c) fprintf(STDERR, "byte %02X: %s vs CP932 %s\n", $b, is_int($v) ? sprintf('U+%04X', $v) : $v, is_int($c) ? sprintf('U+%04X', $c) : $c);
}
/* pairs */
$pairs = [];
for ($l = 0x80; $l <= 0xFF; $l++) {
    if ($sb[$l] !== 'L') continue;
    for ($t = 0; $t <= 0xFF; $t++) {
        $s = chr($l) . chr($t);
        $r = $dec('IBM943', $s);
        $ign = iconv('IBM943', 'UTF-32BE//IGNORE', $s . 'A');
        if ($r === 'X' || $r === 'I') {
            if ($ign !== "\0\0\0A") { fprintf(STDERR, "pair %s not skipped whole\n", bin2hex($s)); exit(1); }
            $v = 0;
        } else {
            $a = $cp1($r);
            if (count($a) !== 1) { fprintf(STDERR, "pair %s reads %d\n", bin2hex($s), count($a)); exit(1); }
            $v = $a[0];
        }
        $c = $dec('CP932', $s);
        $cv = ($c === 'X' || $c === 'I') ? 0 : (count($cp1($c)) === 1 ? $cp1($c)[0] : -1);
        if ($v !== $cv) $pairs[$l << 8 | $t] = $v;
    }
}
/* one character, against CP932 (0xFFFF: refused) */
$enc = [];
for ($c = 0; $c <= 0xFFFF; $c++) {
    if ($c >= 0xD800 && $c <= 0xDFFF) continue;
    $u = mb_chr($c, 'UTF-8');
    $a = @iconv('UTF-8', 'IBM943', $u);
    $b = @iconv('UTF-8', 'CP932', $u);
    if ($a === $b) continue;
    if ($a !== false && strlen($a) > 2) { fprintf(STDERR, "U+%04X writes %s\n", $c, bin2hex($a)); exit(1); }
    $enc[$c] = $a === false ? 0xFFFF : (strlen($a) === 1 ? ord($a) : (ord($a[0]) << 8 | ord($a[1])));
}
foreach ([0x10000, 0x1F600] as $c) if (@iconv('UTF-8', 'IBM943', mb_chr($c, 'UTF-8')) !== false) { fprintf(STDERR, "past the BMP\n"); exit(1); }
$rows = function ($vals, $per) { $o = ''; foreach (array_chunk($vals, $per) as $ch) $o .= "\t" . implode(',', $ch) . ",\n"; return $o; };
$hex = fn($v) => sprintf('0x%04X', $v);
$sbv = array_map(fn($v) => $v === 'L' ? 0xFFFE : ($v === 'E' ? 0xFFFF : $v), $sb);
$h = "/**\n" . $spdx . " *\n"
   . " * glibc's IBM943. GENERATED -- do not hand-edit; re-cut it with\n"
   . " * `XDEBUG_MODE=off php build-aux/gen_iconv_ibm943.php`.\n"
   . " *\n"
   . " * aIcvIbm943Sb: each byte alone (0xFFFE: a lead, 0xFFFF: refused).\n"
   . " * aIcvIbm943Pair: lead << 8 | trail and its character (0: refused) where it\n"
   . " * differs from CP932's, by pair. aIcvIbm943Enc: a character and its bytes\n"
   . " * (0xFFFF: refused) where they differ from CP932's, by character.\n"
   . " */\n";
$h .= "static const sxu16 aIcvIbm943Sb[256] = {\n" . $rows(array_map($hex, $sbv), 16) . "};\n";
ksort($pairs); ksort($enc);
$v = []; foreach ($pairs as $k => $c) { $v[] = $k; $v[] = $c; }
$h .= sprintf("#define PH7_ICV_IBM943_NPAIR %d\n", count($pairs)) . "static const sxu16 aIcvIbm943Pair[PH7_ICV_IBM943_NPAIR * 2] = {\n" . $rows(array_map($hex, $v), 16) . "};\n";
$v = []; foreach ($enc as $c => $b) { $v[] = $c; $v[] = $b; }
$h .= sprintf("#define PH7_ICV_IBM943_NENC %d\n", count($enc)) . "static const sxu16 aIcvIbm943Enc[PH7_ICV_IBM943_NENC * 2] = {\n" . $rows(array_map($hex, $v), 16) . "};\n";
file_put_contents($out, $h);
fprintf(STDERR, "pairs %d enc %d\n", count($pairs), count($enc));
