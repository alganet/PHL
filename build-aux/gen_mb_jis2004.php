<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_mb_jis2004.h -- php's JIS X 0213 (EUC-JP-2004 and
 * SJIS-2004).
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_mb_jis2004.php [<out-header>]
 *
 * JIS X 0213 is two planes of 94x94 cells; php packs them into one LINEAR index
 * L: plane 1's rows 1..94 as rows 0..93, then plane 2's 26 rows in use (1, 3,
 * 4, 5, 8, 12..15, 78..94) as rows 94..119. EUC-JP-2004 writes plane 1 as a
 * high-bit pair and plane 2 behind 0x8F; SJIS-2004 writes plane 1 by Shift_JIS's
 * row arithmetic and plane 2 at leads 0xF0..0xFC, whose first five carry rows
 * 1/8, 3/4, 5/12, 13/14 and 15/78. A cell reads one character, or two (a kana or
 * IPA letter and a combining mark), some past the BMP.
 *
 * aMbJ4: the BMP character of each L, 0 where none or where the SIDE list has
 * it (a two-character cell or one past the BMP). aMbJ4Idx: every one-character
 * L by code point, php's encode first among duplicates. The EXCEPTIONS are the
 * encodes the index does not give (an encoding's own folds), per encoding.
 * Every cell and every BMP and U+2xxxx encode is checked against mbstring.
 */

$out = $argv[1] ?? (__DIR__ . '/../src/ph7/builtin_mb_jis2004.h');
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));
mb_substitute_character('none');
const P2ROWS = [1, 3, 4, 5, 8, 12, 13, 14, 15, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94];
const NL = 120 * 94;
function euc(int $L): string {
    $r = intdiv($L, 94); $c = $L % 94;
    if ($r < 94) {
        return chr(0xA1 + $r) . chr(0xA1 + $c);
    }
    return "\x8F" . chr(0xA0 + P2ROWS[$r - 94]) . chr(0xA1 + $c);
}
/* Shift_JIS-2004 puts plane 2 at leads 0xF0..0xFC two rows a lead, but its
 * first five leads carry rows 1/8, 3/4, 5/12, 13/14 and 15/78 */
const SJIS_P2 = [[1, 8], [3, 4], [5, 12], [13, 14], [15, 78]];
function sjis(int $L): string {
    $r = intdiv($L, 94); $c = $L % 94;
    if ($r >= 94) {
        $R = P2ROWS[$r - 94];
        $lead = 0; $half = 0;
        foreach (SJIS_P2 as $i => $two) {
            if (($k = array_search($R, $two, true)) !== false) {
                $lead = 0xF0 + $i; $half = $k;
            }
        }
        if (!$lead) {
            $lead = 0xF5 + intdiv($R - 79, 2); $half = ($R - 79) % 2;
        }
    } else {
        $lead = ($r >> 1) + ($r < 62 ? 0x81 : 0xC1);
        $half = $r & 1;
    }
    $trail = $half ? 0x9F + $c : 0x40 + $c + ($c >= 0x3F ? 1 : 0);
    return chr($lead) . chr($trail);
}
function cps(string $s, string $e): ?array {
    if (!mb_check_encoding($s, $e)) {
        return null;
    }
    return array_values(unpack('N*', mb_convert_encoding($s, 'UCS-4BE', $e)));
}
$main = array_fill(0, NL, 0);
$side = [];
$single = [];
for ($L = 0; $L < NL; $L++) {
    $a = cps(euc($L), 'EUC-JP-2004');
    $b = cps(sjis($L), 'SJIS-2004');
    if ($a !== $b) {
        fwrite(STDERR, "cell $L reads differently in the two framings\n");
        exit(1);
    }
    if ($a === null) {
        continue;
    }
    if (count($a) === 1 && $a[0] <= 0xFFFF) {
        $main[$L] = $a[0];
    } else {
        $side[$L] = $a;
    }
    if (count($a) === 1) {
        $single[] = [$a[0], $L];
    }
}
function phpL(int $u, string $e): ?string {
    return mb_convert_encoding(mb_chr($u, 'UTF-8'), $e, 'UTF-8');
}
usort($single, function ($x, $y) {
    if ($x[0] !== $y[0]) {
        return $x[0] <=> $y[0];
    }
    $w = phpL($x[0], 'EUC-JP-2004');
    return (euc($y[1]) === $w) <=> (euc($x[1]) === $w) ?: $x[1] <=> $y[1];
});
$first = [];
foreach ($single as [$u, $L]) {
    $first[$u] ??= $L;
}
/* the model each encoding's C side runs, before its exceptions */
function model(int $u, string $e, array $first): string {
    if ($u < 0x80) {
        return chr($u);
    }
    if ($u >= 0xFF61 && $u <= 0xFF9F) {
        return $e === 'EUC-JP-2004' ? "\x8E" . chr($u - 0xFEC0) : chr($u - 0xFEC0);
    }
    if (!isset($first[$u])) {
        return '';
    }
    return $e === 'EUC-JP-2004' ? euc($first[$u]) : sjis($first[$u]);
}
$exc = ['EUC-JP-2004' => [], 'SJIS-2004' => []];
foreach ($exc as $e => $_) {
    foreach ([[0x80, 0xFFFF], [0x20000, 0x2FFFF]] as [$lo, $hi]) {
        for ($u = $lo; $u <= $hi; $u++) {
            if ($u >= 0xD800 && $u <= 0xDFFF) {
                continue;
            }
            $got = phpL($u, $e);
            if ($got !== model($u, $e, $first)) {
                $exc[$e][$u] = $got;
            }
        }
    }
    foreach ([0x5C, 0x7E] as $u) {
        if (phpL($u, $e) !== chr($u)) {
            $exc[$e][$u] = phpL($u, $e);
        }
    }
}
/* the exceptions as L (0xFFFF: written as nothing; 0xFFFE: as its one byte) */
function asL(string $b, string $e): int {
    if ($b === '') {
        return 0xFFFF;
    }
    for ($L = 0; $L < NL; $L++) {
        if (($e === 'EUC-JP-2004' ? euc($L) : sjis($L)) === $b) {
            return $L;
        }
    }
    if (strlen($b) === 1) {
        return 0xF000 | ord($b);
    }
    fwrite(STDERR, "an encode " . bin2hex($b) . " is no cell\n");
    exit(1);
}
$pairs = [];
foreach ($side as $L => $a) {
    if (count($a) === 2) {
        $pairs[] = [$a[0], $a[1], $L];
        if (phpL($a[0], 'EUC-JP-2004') === '' ) {
            fwrite(STDERR, sprintf("pair base U+%04X has no cell alone\n", $a[0]));
        }
        foreach (['EUC-JP-2004', 'SJIS-2004'] as $e) {
            $w = mb_convert_encoding(mb_chr($a[0], 'UTF-8') . mb_chr($a[1], 'UTF-8'), $e, 'UTF-8');
            if ($w !== ($e === 'EUC-JP-2004' ? euc($L) : sjis($L))) {
                fwrite(STDERR, "pair $L is not written as its cell in $e\n");
                exit(1);
            }
        }
    }
}
$h = "/**\n" . $spdx
   . " *\n"
   . " * php's JIS X 0213 for EUC-JP-2004 and SJIS-2004. GENERATED -- do not\n"
   . " * hand-edit; re-cut it with `XDEBUG_MODE=off php build-aux/gen_mb_jis2004.php`.\n"
   . " *\n"
   . " * aMbJ4[L]: the BMP character of linear cell L (plane 1's rows, then plane 2's\n"
   . " * 26 in use), 0 for none or a SIDE cell. aMbJ4Side: L, first and second\n"
   . " * character (0: none) of the cells aMbJ4 leaves out, by L. aMbJ4Idx: every\n"
   . " * one-character L by code point, php's encode first. aMbJ4Pair: base, mark, L.\n"
   . " * aMbJ4ExcEuc/Sjis: code point and L (0xFFFF: nothing; 0xF0nn: the byte nn).\n"
   . " */\n"
   . "#define PH7_MB_J4_NL    " . NL . "\n#define PH7_MB_J4_NSIDE " . count($side) . "\n#define PH7_MB_J4_NIDX  " . count($single)
   . "\n#define PH7_MB_J4_NPAIR " . count($pairs) . "\n#define PH7_MB_J4_NEXCE " . count($exc['EUC-JP-2004'])
   . "\n#define PH7_MB_J4_NEXCS " . count($exc['SJIS-2004']) . "\n\n"
   . "static const sxu16 aMbJ4[PH7_MB_J4_NL] = {\n";
foreach (array_chunk($main, 16) as $row) {
    $h .= "\t" . implode(',', array_map(fn($u) => sprintf('0x%04X', $u), $row)) . ",\n";
}
$h .= "};\nstatic const sxu32 aMbJ4Side[PH7_MB_J4_NSIDE * 3] = {\n";
foreach ($side as $L => $a) {
    $h .= sprintf("\t%d,0x%X,0x%X,\n", $L, $a[0], $a[1] ?? 0);
}
$h .= "};\nstatic const sxu16 aMbJ4Idx[PH7_MB_J4_NIDX] = {\n";
foreach (array_chunk(array_map(fn($x) => $x[1], $single), 16) as $row) {
    $h .= "\t" . implode(',', $row) . ",\n";
}
$h .= "};\nstatic const sxu32 aMbJ4Pair[PH7_MB_J4_NPAIR * 3] = {\n";
foreach ($pairs as [$a, $b, $L]) {
    $h .= sprintf("\t0x%X,0x%X,%d,\n", $a, $b, $L);
}
foreach (['Euc' => 'EUC-JP-2004', 'Sjis' => 'SJIS-2004'] as $n => $e) {
    $N = $n === 'Euc' ? 'NEXCE' : 'NEXCS';
    $h .= "};\nstatic const sxu32 aMbJ4Exc{$n}[PH7_MB_J4_{$N} * 2 + 2] = {\n";
    foreach ($exc[$e] as $u => $b) {
        $h .= sprintf("\t0x%X,0x%X,\n", $u, asL($b, $e));
    }
    $h .= "\t0,0\n";
}
$h .= "};\n";
file_put_contents($out, $h);
fprintf(STDOUT, "%s: %d side, %d single, %d pairs, exceptions EUC %d SJIS %d\n", $out, count($side), count($single), count($pairs), count($exc['EUC-JP-2004']), count($exc['SJIS-2004']));
