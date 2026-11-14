<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_cp932.h -- what glibc's CP932 (Windows-31J) adds to
 * Shift_JIS.
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_cp932.php [<out-header>]
 *
 * CP932's rows 0x81..0x84, 0x88..0x9F and 0xE0..0xEA are JIS X 0208 in its
 * Shift_JIS arrangement, but for six cells Microsoft reads as fullwidth forms
 * (the OVERRIDES); leads 0xF0..0xF9 are the private-use area by arithmetic;
 * the rest -- NEC's row 13 (0x87), NEC's copy of the IBM extensions (0xED,
 * 0xEE) and IBM's own (0xFA..0xFC) -- is the EXTENSION table, 188 cells a
 * lead. A character two cells carry is written into the first of JIS X 0208,
 * row 13, IBM's, NEC's copy; and a few characters CP932 never reads back are
 * still written (the ONE-WAY encodes). Every decode and every BMP encode the
 * tables imply is checked against the oracle's iconv().
 */

$out = $argv[1] ?? (__DIR__ . '/../src/ph7/builtin_cp932.h');
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));

if (!function_exists('iconv') || !defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc') {
    fwrite(STDERR, "the oracle's iconv must be glibc's\n");
    exit(1);
}
const EXT = [0x87, 0xED, 0xEE, 0xFA, 0xFB, 0xFC];
const ENC_ORDER = [0x87, 0xFA, 0xFB, 0xFC, 0xED, 0xEE];
function dec(string $cs, int $l, int $t): ?int {
    $r = @iconv($cs, 'UCS-4BE', chr($l) . chr($t));
    return $r === false || strlen($r) !== 4 ? null : unpack('N', $r)[1];
}
function col(int $t): int { return $t <= 0x7E ? $t - 0x40 : $t - 0x41; }
function trail(int $c): int { return $c < 0x3F ? 0x40 + $c : 0x41 + $c; }

$ext = array_fill(0, count(EXT) * 188, 0);
$over = [];
$read = [];
for ($l = 0x81; $l <= 0xFC; $l++) {
    if ($l >= 0xA0 && $l <= 0xDF) {
        continue;
    }
    for ($t = 0x40; $t <= 0xFC; $t++) {
        if ($t === 0x7F) {
            continue;
        }
        $u = dec('CP932', $l, $t);
        $e = array_search($l, EXT, true);
        if ($l >= 0xF0 && $l <= 0xF9) {
            $want = 0xE000 + ($l - 0xF0) * 188 + col($t);
        } elseif ($e !== false) {
            $want = $u;
            $ext[$e * 188 + col($t)] = $u ?? 0;
        } else {
            $want = dec('SJIS', $l, $t);
            if ($u !== null && $u !== $want) {
                $over[($l << 8) | $t] = $u;
                $want = $u;
            }
        }
        if ($u !== $want) {
            fwrite(STDERR, sprintf("%02X%02X reads U+%04X, the tables say U+%04X\n", $l, $t, $u ?? 0, $want ?? 0));
            exit(1);
        }
        if ($u !== null) {
            $read[$u] ??= ($l << 8) | $t;
        }
    }
}
/* the encode the tables imply, with the one-way encodes still unknown */
function model(int $u, array $over, array $ext): ?int {
    if ($u >= 0xE000 && $u <= 0xE757) {
        $k = $u - 0xE000;
        return ((0xF0 + intdiv($k, 188)) << 8) | trail($k % 188);
    }
    if (($c = array_search($u, $over, true)) !== false) {
        return $c;
    }
    $s = @iconv('UCS-4BE', 'SJIS', pack('N', $u));
    if ($s !== false && strlen($s) === 2 && dec('CP932', ord($s[0]), ord($s[1])) === $u) {
        return (ord($s[0]) << 8) | ord($s[1]);
    }
    foreach (ENC_ORDER as $l) {
        $e = array_search($l, EXT, true);
        for ($c = 0; $c < 188; $c++) {
            if ($ext[$e * 188 + $c] === $u) {
                return ($l << 8) | trail($c);
            }
        }
    }
    return null;
}
$oneway = [];
for ($u = 0x80; $u < 0x10000; $u++) {
    if (($u >= 0xD800 && $u <= 0xDFFF) || ($u >= 0xFF61 && $u <= 0xFF9F) || $u === 0xA5 || $u === 0x203E) {
        continue;
    }
    $s = @iconv('UCS-4BE', 'CP932', pack('N', $u));
    $got = $s === false || $s === '' ? null : (strlen($s) === 2 ? (ord($s[0]) << 8) | ord($s[1]) : -1);
    $want = model($u, $over, $ext);
    if ($want === null && $got !== null && !isset($read[$u])) {
        $oneway[$u] = $got;
        continue;
    }
    if ($got !== $want) {
        fwrite(STDERR, sprintf("U+%04X encodes as %X, the tables say %X\n", $u, $got ?? 0, $want ?? 0));
        exit(1);
    }
}
foreach ([0xA5 => "\x5C", 0x203E => "\x7E"] as $u => $b) {
    if (iconv('UCS-4BE', 'CP932', pack('N', $u)) !== $b) {
        fwrite(STDERR, sprintf("U+%04X is no longer written into 0x%02X\n", $u, ord($b)));
        exit(1);
    }
}
ksort($oneway);
$h = "/**\n" . $spdx
   . " *\n"
   . " * What glibc's CP932 adds to Shift_JIS. GENERATED -- do not hand-edit;\n"
   . " * re-cut it with `XDEBUG_MODE=off php build-aux/gen_cp932.php`.\n"
   . " *\n"
   . " * aCp932Ext: the code point of each cell of leads 0x87, 0xED, 0xEE, 0xFA, 0xFB\n"
   . " * and 0xFC (188 a lead, trails 0x40..0xFC but 0x7F), 0 where none.\n"
   . " * aCp932Over: the JIS X 0208 cells CP932 reads otherwise, as lead<<8|trail and\n"
   . " * code point. aCp932OneWay: code points written into a cell that reads back\n"
   . " * as another, as code point and lead<<8|trail.\n"
   . " */\n"
   . "#define PH7_CP932_NOVER    " . count($over) . "\n"
   . "#define PH7_CP932_NONEWAY  " . count($oneway) . "\n\n"
   . "static const sxu16 aCp932Ext[6 * 188] = {\n";
foreach (array_chunk($ext, 12) as $row) {
    $h .= "\t" . implode(',', array_map(fn($u) => sprintf('0x%04X', $u), $row)) . ",\n";
}
$h .= "};\nstatic const sxu16 aCp932Over[PH7_CP932_NOVER * 2] = {\n";
foreach ($over as $c => $u) {
    $h .= sprintf("\t0x%04X,0x%04X,\n", $c, $u);
}
$h .= "};\nstatic const sxu16 aCp932OneWay[PH7_CP932_NONEWAY * 2] = {\n";
foreach ($oneway as $u => $c) {
    $h .= sprintf("\t0x%04X,0x%04X,\n", $u, $c);
}
$h .= "};\n";
file_put_contents($out, $h);
fprintf(STDOUT, "%s: %d overrides, %d one-way encodes\n", $out, count($over), count($oneway));
