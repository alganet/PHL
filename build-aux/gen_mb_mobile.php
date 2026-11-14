<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_mb_mobile.h -- php's three SJIS-Mobile sets
 * (DOCOMO, KDDI, SOFTBANK) as their differences from php's own CP932.
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_mb_mobile.php [<out-header>]
 *
 * Everything is asked of the running php: each two-byte cell a set decodes
 * differently from CP932 (an emoji, a keycap's two characters, a flag's two
 * regional indicators, or nothing), each character it writes differently, the
 * keycap and flag cells it writes back from two characters, and SOFTBANK's
 * escaped emoji (`ESC $ G` ... `SI`).
 */
$out = $argv[1] ?? __DIR__ . '/../src/ph7/builtin_mb_mobile.h';
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));
$BASE = 'CP932';
$MARK = 0x10FFFD;
$leads = array_merge(range(0x81, 0x9F), range(0xE0, 0xFC));
$cps = function ($b) { $u = unpack('N*', $b); return $u ? array_values($u) : []; };
$u8 = function ($a) { return implode('', array_map(fn($c) => mb_chr($c, 'UTF-8'), $a)); };
$RI = fn($ch) => 0x1F1A5 + ord($ch);
$h = "/**\n" . $spdx . " *\n"
   . " * php's SJIS-Mobile sets as differences from CP932. GENERATED -- do not\n"
   . " * hand-edit; re-cut it with `XDEBUG_MODE=off php build-aux/gen_mb_mobile.php`.\n"
   . " *\n"
   . " * aMbMobDec*: cell (lead index * 189 + trail - 0x40, leads 0x81..0x9F then\n"
   . " * 0xE0..0xFC), count (0: an error), two characters -- by cell. aMbMobEnc*: a\n"
   . " * character alone and its bytes (0xFFFFFFFF: none), by character. aMbMobKey*:\n"
   . " * the keycap cells of '#' and '0'..'9' followed by U+20E3. aMbMobFlag*: two\n"
   . " * regional indicators and their cell. aMbMobEsc: SOFTBANK's escaped emoji --\n"
   . " * set letter << 8 | byte, count, two characters.\n"
   . " */\n";
$rows = function ($vals, $per) { $o = ''; foreach (array_chunk($vals, $per) as $ch) $o .= "\t" . implode(',', $ch) . ",\n"; return $o; };
$hex = fn($v) => sprintf('0x%X', $v);
$sum = '';
foreach (['DOCOMO' => 'Docomo', 'KDDI' => 'Kddi', 'SOFTBANK' => 'Sb'] as $vn => $V) {
    $E = "SJIS-Mobile#$vn";
    mb_substitute_character($MARK);
    $dec = []; $key = []; $flag = [];
    foreach ($leads as $li => $lead) {
        for ($t = 0; $t <= 0xFF; $t++) {
            $s = chr($lead) . chr($t);
            $a = $cps(mb_convert_encoding($s, 'UTF-32BE', $E));
            $b = $cps(mb_convert_encoding($s, 'UTF-32BE', $BASE));
            if (mb_strlen($s . 'A', $E) - count($a) !== mb_strlen($s . 'A', $BASE) - count($b)) { fwrite(STDERR, "$E consumes differently: " . bin2hex($s) . "\n"); exit(1); }
            if ($a === $b) continue;
            if ($t < 0x40 || $t > 0xFC) { fwrite(STDERR, "$E trail outside 40..FC: " . bin2hex($s) . "\n"); exit(1); }
            $idx = $li * 189 + $t - 0x40;
            if ($a === [$MARK]) { $dec[$idx] = [0, 0, 0]; continue; }
            if (in_array($MARK, $a, true) || count($a) > 2) { fwrite(STDERR, "$E cell " . bin2hex($s) . "\n"); exit(1); }
            $dec[$idx] = [count($a), $a[0], $a[1] ?? 0];
            $bytes = $lead << 8 | $t;
            if (count($a) === 2) {
                if ($a[1] === 0x20E3) { $key[$a[0] === 0x23 ? 0 : $a[0] - 0x30 + 1] = $bytes; }
                elseif ($a[0] >= 0x1F1E6 && $a[0] <= 0x1F1FF && $a[1] >= 0x1F1E6 && $a[1] <= 0x1F1FF) { $flag[] = [$a[0], $a[1], $bytes]; }
                else { fwrite(STDERR, "$E two characters " . bin2hex($s) . "\n"); exit(1); }
            }
        }
    }
    for ($c = 0; $c <= 0xFF; $c++) {
        if ($c === 0x1B && $vn === 'SOFTBANK') continue;
        if (mb_convert_encoding(chr($c), 'UTF-32BE', $E) !== mb_convert_encoding(chr($c), 'UTF-32BE', $BASE)) { fwrite(STDERR, "$E byte $c\n"); exit(1); }
    }
    if (count($key) !== 11) { fwrite(STDERR, "$E keycaps " . count($key) . "\n"); exit(1); }
    ksort($key);
    /* written back: each keycap and flag as its cell */
    foreach ($key as $k => $bytes) { $d = $k ? 0x30 + $k - 1 : 0x23; if (mb_convert_encoding($u8([$d, 0x20E3]), $E, 'UTF-8') !== chr($bytes >> 8) . chr($bytes & 0xFF)) { fwrite(STDERR, "$E keycap $k\n"); exit(1); } }
    foreach ($flag as [$p, $q, $bytes]) { if (mb_convert_encoding($u8([$p, $q]), $E, 'UTF-8') !== chr($bytes >> 8) . chr($bytes & 0xFF)) { fwrite(STDERR, "$E flag\n"); exit(1); } }
    /* and no other regional-indicator pair */
    mb_substitute_character('none');
    for ($p = 0x1F1E6; $p <= 0x1F1FF; $p++) for ($q = 0x1F1E6; $q <= 0x1F1FF; $q++) {
        $got = mb_convert_encoding($u8([$p, $q]), $E, 'UTF-8');
        $known = array_values(array_filter($flag, fn($f) => $f[0] === $p && $f[1] === $q));
        if (!$known && $got !== '') { fwrite(STDERR, sprintf("$E pair %X %X\n", $p, $q)); exit(1); }
    }
    /* one character alone, against CP932 ('none': an error writes nothing) */
    $enc = [];
    foreach ([[0, 0xFFFF], [0x10000, 0x1FFFF], [0xF0000, 0xFFFFF]] as [$x, $y]) {
        for ($c = $x; $c <= $y; $c++) {
            if ($c >= 0xD800 && $c <= 0xDFFF) continue;
            $u = mb_chr($c, 'UTF-8');
            $a = mb_convert_encoding($u, $E, 'UTF-8');
            if ($a === mb_convert_encoding($u, $BASE, 'UTF-8')) continue;
            if (strlen($a) > 2) { fwrite(STDERR, sprintf("$E U+%X is %s\n", $c, bin2hex($a))); exit(1); }
            $enc[$c] = $a === '' ? 0xFFFFFFFF : (strlen($a) === 1 ? ord($a) : (ord($a[0]) << 8 | ord($a[1])));
        }
    }
    ksort($dec); ksort($enc);
    $v = []; foreach ($dec as $idx => $r) { $v[] = $idx; $v[] = $r[0]; $v[] = $r[1]; $v[] = $r[2]; }
    $h .= sprintf("#define PH7_MB_MOB_NDEC_%s %d\n", strtoupper($V), count($dec));
    $h .= "static const sxu32 aMbMobDec$V" . "[" . count($dec) . " * 4] = {\n" . $rows(array_map($hex, $v), 12) . "};\n";
    $v = []; foreach ($enc as $c => $s) { $v[] = $c; $v[] = $s; }
    $h .= sprintf("#define PH7_MB_MOB_NENC_%s %d\n", strtoupper($V), count($enc));
    $h .= "static const sxu32 aMbMobEnc$V" . "[" . count($enc) . " * 2] = {\n" . $rows(array_map($hex, $v), 12) . "};\n";
    $h .= "static const sxu16 aMbMobKey$V" . "[11] = { " . implode(',', array_map($hex, $key)) . " };\n";
    $v = []; foreach ($flag as [$p, $q, $bytes]) { $v[] = $p; $v[] = $q; $v[] = $bytes; }
    $h .= sprintf("#define PH7_MB_MOB_NFLAG_%s %d\n", strtoupper($V), count($flag));
    if ($flag) $h .= "static const sxu32 aMbMobFlag$V" . "[" . count($flag) . " * 3] = {\n" . $rows(array_map($hex, $v), 12) . "};\n";
    $sum .= sprintf("%s: dec %d enc %d flags %d; ", $vn, count($dec), count($enc), count($flag));
}
/* SOFTBANK's escapes */
mb_substitute_character($MARK);
$esc = [];
foreach (str_split('EFGOPQ') as $L) {
    for ($c = 0x21; $c <= 0x7A; $c++) {
        $a = $cps(mb_convert_encoding("\x1B\$" . $L . chr($c) . "\x0F", 'UTF-32BE', 'SJIS-Mobile#SOFTBANK'));
        if ($a === [$MARK, 0x0F]) continue;   /* no emoji: the run ends in an error, SI is a byte */
        if (in_array($MARK, $a, true) || count($a) > 2) { fwrite(STDERR, "esc $L $c\n"); exit(1); }
        $esc[] = [ord($L) << 8 | $c, count($a), $a[0], $a[1] ?? 0];
    }
}
$v = []; foreach ($esc as $r) { foreach ($r as $x) $v[] = $x; }
$h .= sprintf("#define PH7_MB_MOB_NESC %d\n", count($esc));
$h .= "static const sxu32 aMbMobEsc[" . count($esc) . " * 4] = {\n" . $rows(array_map($hex, $v), 12) . "};\n";
file_put_contents($out, $h);
fprintf(STDERR, "%sesc %d\n", $sum, count($esc));
