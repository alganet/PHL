<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_mb_kddi_jis.h -- php's ISO-2022-JP-MOBILE#KDDI as
 * its differences from php's own CP932.
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_mb_kddi_jis.php [<out-header>]
 *
 * Asked of the running php: each JIS X 0208 cell (behind `ESC $ B`) it reads
 * differently from CP932's twin cell (an emoji, a keycap's or flag's two
 * characters, or nothing), and each character it writes differently from what
 * CP932's bytes say -- the set and the bytes.
 */
$out = $argv[1] ?? __DIR__ . '/../src/ph7/builtin_mb_kddi_jis.h';
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));
$E = 'ISO-2022-JP-MOBILE#KDDI';
$cps = function ($b) { $u = unpack('N*', $b); return $u ? array_values($u) : []; };
$u8 = function ($a) { return implode('', array_map(fn($c) => mb_chr($c, 'UTF-8'), $a)); };
/* kuten s (row-1)*94+(cell-1) as Shift_JIS bytes */
$sjis = function ($s) { $r = intdiv($s, 94); $c = $s % 94; $lead = ($r >> 1) + ($r < 62 ? 0x81 : 0xC1); $t = ($r & 1) ? 0x9F + $c : 0x40 + $c + ($c >= 0x3F ? 1 : 0); return chr($lead) . chr($t); };
/* CP932's bytes as this encoding's set and value: 1 ASCII, 3 kana, 4 JIS X 0208 (JIS bytes), 0 none */
$fromSjis = function ($b) {
    if ($b === '') return [0, 0];
    if (strlen($b) === 1) { $o = ord($b); return $o < 0x80 ? [1, $o] : ($o >= 0xA1 && $o <= 0xDF ? [3, $o & 0x7F] : [0, 0]); }
    $l = ord($b[0]); $t = ord($b[1]);
    $r = ($l <= 0x9F ? $l - 0x81 : $l - 0xC1) * 2; if ($t >= 0x9F) { $r++; $c = $t - 0x9F; } else { $c = $t - 0x40 - ($t > 0x7F ? 1 : 0); }
    if ($r >= 94) return [0, 0];
    return [4, (0x21 + $r) << 8 | (0x21 + $c)];
};
$fromKddi = function ($b) {
    if ($b === '') return [0, 0];
    if (substr($b, -3) === "\x1B(B") $b = substr($b, 0, -3);
    if (strlen($b) === 1) return [1, ord($b)];
    if (substr($b, 0, 3) === "\x1B(I" && strlen($b) === 4) return [3, ord($b[3])];
    if (substr($b, 0, 3) === "\x1B\$B" && strlen($b) === 5) return [4, ord($b[3]) << 8 | ord($b[4])];
    return [-1, 0];
};
mb_substitute_character(0x10FFFD);
$dec = []; $key = []; $flag = [];
for ($s = 0; $s < 94 * 94; $s++) {
    $jis = chr(0x21 + intdiv($s, 94)) . chr(0x21 + $s % 94);
    $a = $cps(mb_convert_encoding("\x1B\$B" . $jis . "\x1B(B", 'UTF-32BE', $E));
    $b = $cps(mb_convert_encoding($sjis($s), 'UTF-32BE', 'CP932'));
    if ($a === $b) continue;
    if ($a === [0x10FFFD]) { $dec[$s] = [0, 0, 0]; continue; }
    if (count($a) > 2 || in_array(0x10FFFD, $a, true)) { fwrite(STDERR, "cell $s\n"); exit(1); }
    $dec[$s] = [count($a), $a[0], $a[1] ?? 0];
    if (count($a) === 2 && $a[1] !== 0x20E3 && !($a[0] >= 0x1F1E6 && $a[0] <= 0x1F1FF)) { fwrite(STDERR, "two $s\n"); exit(1); }
}
/* the keycaps and flags as php's writer puts them (the '#' keycap's cell does
 * not read back as one: it is outside the emoji rows) */
mb_substitute_character('none');
foreach (array_merge([0x23], range(0x30, 0x39)) as $k => $d) {
    $r = $fromKddi(mb_convert_encoding($u8([$d, 0x20E3]), $E, 'UTF-8'));
    if ($r[0] !== 4) { fwrite(STDERR, "keycap $d\n"); exit(1); }
    $key[$k] = $r[1];
}
mb_substitute_character('long');   /* an error writes text: one cell is a glued pair */
for ($p = 0x1F1E6; $p <= 0x1F1FF; $p++) for ($q = 0x1F1E6; $q <= 0x1F1FF; $q++) {
    $got = mb_convert_encoding($u8([$p, $q]), $E, 'UTF-8');
    $r = $fromKddi($got);
    if ($r[0] !== 4) continue;   /* not one cell: written apart */
    $flag[] = [$p, $q, $r[1]];
}
mb_substitute_character('none');
$enc = [];
foreach ([[0, 0xFFFF], [0x10000, 0x1FFFF], [0xF0000, 0xFFFFF]] as [$x, $y]) {
    for ($c = $x; $c <= $y; $c++) {
        if ($c >= 0xD800 && $c <= 0xDFFF) continue;
        $u = mb_chr($c, 'UTF-8');
        $k = $fromKddi(mb_convert_encoding($u, $E, 'UTF-8'));
        if ($k[0] < 0) { fwrite(STDERR, sprintf("U+%X shape\n", $c)); exit(1); }
        $b = $fromSjis(mb_convert_encoding($u, 'CP932', 'UTF-8'));
        if ($c === 0) { $b = [1, 0]; }
        if ($k === $b) continue;
        $enc[$c] = $k[0] << 16 | $k[1];
    }
}
ksort($dec); ksort($enc);
$rows = function ($vals, $per) { $o = ''; foreach (array_chunk($vals, $per) as $ch) $o .= "\t" . implode(',', $ch) . ",\n"; return $o; };
$hex = fn($v) => sprintf('0x%X', $v);
$h = "/**\n" . $spdx . " *\n"
   . " * php's ISO-2022-JP-MOBILE#KDDI as differences from CP932. GENERATED -- do\n"
   . " * not hand-edit; re-cut it with `XDEBUG_MODE=off php build-aux/gen_mb_kddi_jis.php`.\n"
   . " *\n"
   . " * aMbKjDec: kuten (row * 94 + cell, from 0), count (0: an error), two\n"
   . " * characters -- by kuten; else the cell reads as CP932's twin. aMbKjEnc: a\n"
   . " * character and set << 16 | bytes (set 0: none, 1 ASCII, 3 kana, 4 JIS X\n"
   . " * 0208), by character; else CP932's bytes say. aMbKjKey: the JIS X 0208 cells\n"
   . " * of '#' and '0'..'9' followed by U+20E3. aMbKjFlag: two regional indicators\n"
   . " * and their cell.\n"
   . " */\n";
$v = []; foreach ($dec as $s => $r) { $v[] = $s; $v[] = $r[0]; $v[] = $r[1]; $v[] = $r[2]; }
$h .= sprintf("#define PH7_MB_KJ_NDEC %d\n", count($dec)) . "static const sxu32 aMbKjDec[PH7_MB_KJ_NDEC * 4] = {\n" . $rows(array_map($hex, $v), 12) . "};\n";
$v = []; foreach ($enc as $c => $w) { $v[] = $c; $v[] = $w; }
$h .= sprintf("#define PH7_MB_KJ_NENC %d\n", count($enc)) . "static const sxu32 aMbKjEnc[PH7_MB_KJ_NENC * 2] = {\n" . $rows(array_map($hex, $v), 12) . "};\n";
$h .= "static const sxu16 aMbKjKey[11] = { " . implode(',', array_map($hex, $key)) . " };\n";
$v = []; foreach ($flag as [$p, $q, $w]) { $v[] = $p; $v[] = $q; $v[] = $w; }
$h .= sprintf("#define PH7_MB_KJ_NFLAG %d\n", count($flag)) . "static const sxu32 aMbKjFlag[PH7_MB_KJ_NFLAG * 3] = {\n" . $rows(array_map($hex, $v), 12) . "};\n";
file_put_contents($out, $h);
fprintf(STDERR, "dec %d enc %d flags %d\n", count($dec), count($enc), count($flag));
