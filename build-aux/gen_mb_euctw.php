<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_mb_euctw.h -- php's mbstring EUC-TW.
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_mb_euctw.php [<out-header>]
 *
 * php's EUC-TW is the older CNS 11643: plane 1 as the bare pair, planes 1, 2
 * and 14 behind 0x8E 0xA1 / 0xA2 / 0xAE -- every character in the BMP. Each
 * plane is a table of 94-cell rows up to its last one in use (0 where a cell
 * reads nothing); aMbEucTwIdx lists every assigned cell, as plane-major cell
 * index (plane 1, 2, 14 in that order, plane p's row r cell c at
 * base_p + r * 94 + c), sorted by code point and, among a code point's cells,
 * the one php's encoder writes first. Every decode and every BMP encode is
 * checked against the oracle's mbstring.
 */

$out = $argv[1] ?? (__DIR__ . '/../src/ph7/builtin_mb_euctw.h');
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));

if (!function_exists('mb_convert_encoding')) {
    fwrite(STDERR, "the oracle needs mbstring\n");
    exit(1);
}
mb_substitute_character('none');
const PLANES = [1 => "\x8E\xA1", 2 => "\x8E\xA2", 14 => "\x8E\xAE"];
function dec(string $s): int {
    if (!mb_check_encoding($s, 'EUC-TW')) {
        return 0;
    }
    $r = mb_convert_encoding($s, 'UCS-4BE', 'EUC-TW');
    return strlen($r) === 4 ? unpack('N', $r)[1] : -1;
}
$tab = [];
$rows = [];
foreach (PLANES as $p => $pre) {
    $t = [];
    $last = -1;
    for ($r = 0; $r < 94; $r++) {
        for ($c = 0; $c < 94; $c++) {
            $u = dec($pre . chr(0xA1 + $r) . chr(0xA1 + $c));
            if ($u < 0 || $u > 0xFFFF) {
                fwrite(STDERR, "plane $p cell $r/$c is no single BMP character\n");
                exit(1);
            }
            if ($p === 1 && $u !== dec(chr(0xA1 + $r) . chr(0xA1 + $c))) {
                fwrite(STDERR, "plane 1's bare pair $r/$c reads otherwise\n");
                exit(1);
            }
            $t[$r * 94 + $c] = $u;
            if ($u) {
                $last = $r;
            }
        }
    }
    $rows[$p] = $last + 1;
    $tab[$p] = array_slice($t, 0, $rows[$p] * 94);
}
$base = [1 => 0, 2 => $rows[1] * 94, 14 => ($rows[1] + $rows[2]) * 94];
/* every assigned cell, by code point; php's own encode first among ties */
$cells = [];
foreach ($tab as $p => $t) {
    foreach ($t as $i => $u) {
        if ($u) {
            $cells[] = [$u, $base[$p] + $i, $p, $i];
        }
    }
}
$chosen = [];
foreach ($cells as [$u, $idx, $p, $i]) {
    if (!isset($chosen[$u])) {
        $o = mb_convert_encoding(mb_chr($u, 'UTF-8'), 'EUC-TW', 'UTF-8');
        $chosen[$u] = $o;
    }
}
function bytes(int $p, int $i): string {
    $r = chr(0xA1 + intdiv($i, 94)) . chr(0xA1 + $i % 94);
    return $p === 1 ? $r : PLANES[$p] . $r;
}
usort($cells, function ($a, $b) use ($chosen) {
    if ($a[0] !== $b[0]) {
        return $a[0] <=> $b[0];
    }
    $ca = bytes($a[2], $a[3]) === $chosen[$a[0]];
    $cb = bytes($b[2], $b[3]) === $chosen[$b[0]];
    return $cb <=> $ca ?: $a[1] <=> $b[1];
});
foreach ($cells as $k => [$u, $idx, $p, $i]) {
    if (($k === 0 || $cells[$k - 1][0] !== $u) && bytes($p, $i) !== $chosen[$u]) {
        fwrite(STDERR, sprintf("U+%04X: php writes %s, no cell of ours\n", $u, bin2hex($chosen[$u])));
        exit(1);
    }
}
/* no BMP code point php writes that no cell reads */
$have = array_flip(array_map(fn($x) => $x[0], $cells));
for ($u = 0x80; $u < 0x10000; $u++) {
    if (($u >= 0xD800 && $u <= 0xDFFF) || isset($have[$u])) {
        continue;
    }
    if (mb_convert_encoding(mb_chr($u, 'UTF-8'), 'EUC-TW', 'UTF-8') !== '') {
        fwrite(STDERR, sprintf("U+%04X is written one-way\n", $u));
        exit(1);
    }
}
$h = "/**\n" . $spdx
   . " *\n"
   . " * php's mbstring EUC-TW. GENERATED -- do not hand-edit; re-cut it with\n"
   . " * `XDEBUG_MODE=off php build-aux/gen_mb_euctw.php`.\n"
   . " *\n"
   . " * aMbEucTw: planes 1, 2 and 14 back to back, 94-cell rows up to each one's last\n"
   . " * in use (PH7_MB_EUCTW_ROWS1/2/14), 0 where a cell reads nothing. aMbEucTwIdx:\n"
   . " * every assigned cell's index into it, by code point, php's encode first.\n"
   . " */\n"
   . "#define PH7_MB_EUCTW_ROWS1  {$rows[1]}\n#define PH7_MB_EUCTW_ROWS2  {$rows[2]}\n#define PH7_MB_EUCTW_ROWS14 {$rows[14]}\n"
   . "#define PH7_MB_EUCTW_NIDX   " . count($cells) . "\n\n"
   . "static const sxu16 aMbEucTw[(PH7_MB_EUCTW_ROWS1 + PH7_MB_EUCTW_ROWS2 + PH7_MB_EUCTW_ROWS14) * 94] = {\n";
$all = array_merge($tab[1], $tab[2], $tab[14]);
foreach (array_chunk($all, 16) as $row) {
    $h .= "\t" . implode(',', array_map(fn($u) => sprintf('0x%04X', $u), $row)) . ",\n";
}
$h .= "};\nstatic const sxu16 aMbEucTwIdx[PH7_MB_EUCTW_NIDX] = {\n";
foreach (array_chunk(array_map(fn($x) => $x[1], $cells), 16) as $row) {
    $h .= "\t" . implode(',', $row) . ",\n";
}
$h .= "};\n";
file_put_contents($out, $h);
fprintf(STDOUT, "%s: rows %d/%d/%d, %d cells\n", $out, $rows[1], $rows[2], $rows[14], count($cells));
