<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_mb_big5.h -- php's mbstring BIG-5 and CP950.
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_mb_big5.php [<out-header>]
 *
 * php's BIG-5 table is not glibc's (builtin_big5.h): it carries the ETEN
 * extensions (kana, Cyrillic, more symbols) and reads a few cells otherwise.
 * Its CP950 is that table again with the private-use area in the leads around
 * it and some cells read as Microsoft does. Both are written here as RUNS over
 * the cell index (lead - 0x81) * 157 + column (trails 0x40..0x7E, 0xA1..0xFE):
 * first index, length, first code point (0: unassigned), each step one code
 * point on -- BIG-5's against glibc's table, CP950's against BIG-5's. An
 * encode follows glibc's cell when the encoding reads it back, else the first
 * run cell carrying the character, else the EXCEPTIONS here. Every decode and
 * every BMP encode is checked against the oracle's mbstring.
 */

$out = $argv[1] ?? (__DIR__ . '/../src/ph7/builtin_mb_big5.h');
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));

if (!function_exists('mb_convert_encoding') || !function_exists('iconv') || ICONV_IMPL !== 'glibc') {
    fwrite(STDERR, "the oracle needs mbstring and glibc's iconv\n");
    exit(1);
}
mb_substitute_character('none');
const NIDX = 126 * 157;
function cell(int $idx): array {
    $l = 0x81 + intdiv($idx, 157); $c = $idx % 157;
    return [$l, $c < 0x3F ? 0x40 + $c : 0xA1 + $c - 0x3F];
}
function idx(int $l, int $t): int { return ($l - 0x81) * 157 + ($t <= 0x7E ? $t - 0x40 : 0x3F + $t - 0xA1); }
function mbdec(string $e, int $idx): int {
    [$l, $t] = cell($idx);
    $s = chr($l) . chr($t);
    if (!mb_check_encoding($s, $e)) {
        return 0;
    }
    $r = mb_convert_encoding($s, 'UCS-4BE', $e);
    return strlen($r) === 4 ? unpack('N', $r)[1] : -1;
}
function glibc(int $idx): int {
    [$l, $t] = cell($idx);
    if ($l < 0xA1 || $l > 0xF9) {
        return 0;
    }
    $r = @iconv('BIG5', 'UCS-4BE', chr($l) . chr($t));
    return $r === false || strlen($r) !== 4 ? 0 : unpack('N', $r)[1];
}
function runs(array $base, array $want): array {
    $runs = [];
    for ($i = 0; $i < NIDX; $i++) {
        if ($base[$i] === $want[$i]) {
            continue;
        }
        $n = count($runs);
        if ($n) {
            [$s, $len, $cp] = $runs[$n - 1];
            if ($s + $len === $i && ($cp === 0 ? $want[$i] === 0 : $want[$i] === $cp + $len) && $len < 0xFFFF) {
                $runs[$n - 1][1]++;
                continue;
            }
        }
        $runs[] = [$i, 1, $want[$i]];
    }
    return $runs;
}
function apply(array $base, array $runs): array {
    foreach ($runs as [$s, $len, $cp]) {
        for ($k = 0; $k < $len; $k++) {
            $base[$s + $k] = $cp ? $cp + $k : 0;
        }
    }
    return $base;
}
$g = $b5 = $c9 = [];
for ($i = 0; $i < NIDX; $i++) {
    $g[$i] = glibc($i);
    $b5[$i] = mbdec('BIG-5', $i);
    $c9[$i] = mbdec('CP950', $i);
    if ($b5[$i] < 0 || $c9[$i] < 0 || $b5[$i] > 0xFFFF || $c9[$i] > 0xFFFF) {
        fwrite(STDERR, sprintf("cell %d reads more than one BMP character\n", $i));
        exit(1);
    }
}
$rB = runs($g, $b5);
$rC = runs($b5, $c9);
if (apply($g, $rB) !== $b5 || apply($b5, $rC) !== $c9) {
    fwrite(STDERR, "the runs do not reproduce the tables\n");
    exit(1);
}
/* the encode the C side does, before its exceptions */
function model(int $u, array $tab, array $runs): int {
    $r = @iconv('UCS-4BE', 'BIG5', pack('N', $u));
    if ($r !== false && strlen($r) === 2) {
        $i = idx(ord($r[0]), ord($r[1]));
        if ($tab[$i] === $u) {
            return (ord($r[0]) << 8) | ord($r[1]);
        }
    }
    foreach ($runs as $run) {
        foreach ($run as [$s, $len, $cp]) {
            if ($cp && $u >= $cp && $u < $cp + $len) {
                [$l, $t] = cell($s + $u - $cp);
                return ($l << 8) | $t;
            }
        }
    }
    return 0;
}
$exc = ['BIG-5' => [], 'CP950' => []];
foreach (['BIG-5' => [$b5, [$rB]], 'CP950' => [$c9, [$rC, $rB]]] as $e => [$tab, $rr]) {
    for ($u = 0x80; $u < 0x10000; $u++) {
        if ($u >= 0xD800 && $u <= 0xDFFF) {
            continue;
        }
        $o = mb_convert_encoding(mb_chr($u, 'UTF-8'), $e, 'UTF-8');
        $got = $o === '' ? 0 : (strlen($o) === 2 ? (ord($o[0]) << 8) | ord($o[1]) : ord($o[0]));
        $want = model($u, $tab, $rr);
        if ($e === 'CP950' && $want) {
            /* a BIG-5 run cell CP950 reads otherwise is no answer */
            [$l, $t] = [$want >> 8, $want & 0xFF];
            if ($tab[idx($l, $t)] !== $u) {
                $want = 0;
            }
        }
        if ($got !== $want) {
            $exc[$e][$u] = $got;
        }
    }
}
$h = "/**\n" . $spdx
   . " *\n"
   . " * php's mbstring BIG-5 and CP950. GENERATED -- do not hand-edit; re-cut it\n"
   . " * with `XDEBUG_MODE=off php build-aux/gen_mb_big5.php`.\n"
   . " *\n"
   . " * aMbBig5Run / aMbCp950Run: index, length, first code point (0: none) over\n"
   . " * the cell index (lead - 0x81) * 157 + column, in index order -- BIG-5's\n"
   . " * against glibc's table, CP950's against BIG-5's. aMbBig5Exc / aMbCp950Exc:\n"
   . " * code point and the bytes written for it (0: none), where the encode the\n"
   . " * runs imply is not php's.\n"
   . " */\n";
foreach (['Big5' => [$rB, $exc['BIG-5']], 'Cp950' => [$rC, $exc['CP950']]] as $n => [$r, $x]) {
    $N = strtoupper($n);
    $h .= "#define PH7_MB_{$N}_NRUN  " . count($r) . "\n#define PH7_MB_{$N}_NEXC  " . count($x) . "\n";
    $h .= "static const sxu16 aMb{$n}Run[PH7_MB_{$N}_NRUN * 3] = {\n";
    foreach (array_chunk($r, 6) as $chunk) {
        $h .= "\t" . implode(',', array_map(fn($q) => sprintf('%d,%d,0x%04X', $q[0], $q[1], $q[2]), $chunk)) . ",\n";
    }
    $h .= "};\nstatic const sxu16 aMb{$n}Exc[PH7_MB_{$N}_NEXC * 2 + 2] = {\n";
    foreach (array_chunk($x, 8, true) as $chunk) {
        $h .= "\t" . implode(',', array_map(fn($u, $c) => sprintf('0x%04X,0x%04X', $u, $c), array_keys($chunk), $chunk)) . ",\n";
    }
    $h .= "\t0,0\n};\n";
}
file_put_contents($out, $h);
fprintf(STDOUT, "%s: BIG-5 %d runs %d exceptions, CP950 %d runs %d exceptions\n", $out,
    count($rB), count($exc['BIG-5']), count($rC), count($exc['CP950']));
