<?php
/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Generate src/ph7/builtin_eucjpms.h -- what glibc's EUC-JP-MS adds to EUC-JP.
 *
 * Run:  XDEBUG_MODE=off php build-aux/gen_eucjpms.php [<out-header>]
 *
 * EUC-JP-MS is EUC-JP read the way CP932 reads its JIS X 0208 cells (the six
 * fullwidth forms, builtin_cp932.h), with NEC's row 13 in 0xAD (CP932's lead
 * 0x87), the private-use area in 0xF5..0xFE and 0x8F 0xF5..0xFE, U+FFE4 in
 * JIS X 0212's 0x8FA2C3, and IBM's extensions that neither set has in
 * 0x8FF3F3..0x8FF4FE -- the IBM table here. An unassigned two-byte cell is
 * refused two bytes long (one after 0xA0), an unassigned three-byte cell
 * three. Every decode, every refusal length and every BMP encode the
 * tables imply is checked against the oracle's iconv().
 */

$out = $argv[1] ?? (__DIR__ . '/../src/ph7/builtin_eucjpms.h');
$spdx = implode('', array_slice(file(__DIR__ . '/gen_jis.php'), 2, 2));

if (!function_exists('iconv') || !defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc') {
    fwrite(STDERR, "the oracle's iconv must be glibc's\n");
    exit(1);
}
function dec(string $cs, string $s): ?int {
    $r = @iconv($cs, 'UCS-4BE', $s);
    return $r === false || strlen($r) !== 4 ? null : unpack('N', $r)[1];
}
/* whether //IGNORE stepping $k bytes over the head of $s answers what glibc
 * does, for tails a stray trail byte would pair with -- so that a one-byte
 * and a two-byte step differ wherever anything could tell them apart */
function steps(string $s, int $k): bool {
    $ig = fn($x) => (string)@iconv('EUC-JP-MS', 'UTF-8//IGNORE', $x);
    foreach (["ZZ", "\xA1\xA1Z", "\xA1Z", "\xF5\xA1Z", "\x8E\xB1Z", "\xB0\xA1Z"] as $x) {
        if ($ig($s . $x) !== $ig(substr($s, $k) . $x)) {
            return false;
        }
    }
    return true;
}
/* JIS row/cell (0xA1-based) as CP932's Shift_JIS bytes */
function sjis(int $l, int $t): string {
    $r = $l - 0xA0; $c = $t - 0xA0;
    $b1 = intdiv($r + 1, 2) + ($r <= 62 ? 0x80 : 0xC0);
    $b2 = ($r & 1) ? ($c + 0x3F >= 0x7F ? $c + 0x40 : $c + 0x3F) : $c + 0x9E;
    return chr($b1) . chr($b2);
}
function fail(string $m) { fwrite(STDERR, $m . "\n"); exit(1); }

$ibm = [];
$model3 = [];
for ($l = 0xA1; $l <= 0xFE; $l++) {
    for ($t = 0xA1; $t <= 0xFE; $t++) {
        /* two bytes */
        $u = dec('EUC-JP-MS', chr($l) . chr($t));
        if ($l >= 0xF5) {
            $want = 0xE000 + ($l - 0xF5) * 94 + ($t - 0xA1);
        } elseif ($l === 0xAD) {
            $k = $t - 0xA1;
            $want = dec('CP932', "\x87" . chr($k < 0x3F ? 0x40 + $k : 0x41 + $k));
        } else {
            $want = dec('EUC-JP', chr($l) . chr($t));
            $c = dec('CP932', sjis($l, $t));
            if ($c !== null && $want !== null && $c !== $want) {
                $want = $c;
            }
        }
        if ($u !== $want) {
            fail(sprintf("%02X%02X reads U+%04X, the model says U+%04X", $l, $t, $u ?? 0, $want ?? 0));
        }
        if ($u === null && !steps(chr($l) . chr($t), $l === 0xA0 ? 1 : 2)) {
            fail(sprintf("%02X%02X is not refused %d bytes long", $l, $t, $l === 0xA0 ? 1 : 2));
        }
        /* three bytes */
        $s = "\x8F" . chr($l) . chr($t);
        $u = dec('EUC-JP-MS', $s);
        if ($l >= 0xF5) {
            $want = 0xE3AC + ($l - 0xF5) * 94 + ($t - 0xA1);
        } elseif (($l === 0xF3 && $t >= 0xF3) || $l === 0xF4) {
            $want = $u;
            if ($u === null) {
                fail(sprintf("8F%02X%02X is no IBM extension", $l, $t));
            }
            $ibm[] = $u;
        } elseif ($l === 0xA2 && $t === 0xC3) {
            $want = 0xFFE4;
        } else {
            $want = dec('EUC-JP', $s);
        }
        if ($u !== $want) {
            fail(sprintf("8F%02X%02X reads U+%04X, the model says U+%04X", $l, $t, $u ?? 0, $want ?? 0));
        }
        if ($u === null && !steps($s, 3)) {
            fail(sprintf("8F%02X%02X is not refused three bytes long", $l, $t));
        }
    }
}
if (count($ibm) !== 106) {
    fail("the IBM block is not 106 cells");
}
/* every BMP encode, against the order the C side writes in */
$cp932Fix = [0xFF5E => "\xA1\xC1", 0x2225 => "\xA1\xC2", 0xFF0D => "\xA1\xDD", 0xFFE0 => "\xA1\xF1",
    0xFFE1 => "\xA1\xF2", 0xFFE2 => "\xA2\xCC", 0xA2 => "\xA1\xF1", 0xA3 => "\xA1\xF2", 0xAC => "\xA2\xCC",
    0x2014 => "\xA1\xBD", 0x2016 => "\xA1\xC2", 0x2212 => "\xA1\xDD", 0x301C => "\xA1\xC1",
    0xA6 => "\x8F\xA2\xC3", 0xFFE4 => "\x8F\xA2\xC3", 0xA5 => "\x5C", 0x203E => "\x7E"];
for ($u = 0x80; $u < 0x10000; $u++) {
    if ($u >= 0xD800 && $u <= 0xDFFF) {
        continue;
    }
    $got = @iconv('UCS-4BE', 'EUC-JP-MS', pack('N', $u));
    $got = $got === false || $got === '' ? null : $got;
    $want = null;
    if (isset($cp932Fix[$u])) {
        $want = $cp932Fix[$u];
    } elseif ($u >= 0xE000 && $u <= 0xE757) {
        $k = $u - 0xE000;
        $want = ($k >= 940 ? "\x8F" : '') . chr(0xF5 + intdiv($k % 940, 94)) . chr(0xA1 + $k % 940 % 94);
    } else {
        $e = @iconv('UCS-4BE', 'EUC-JP', pack('N', $u));
        if ($e !== false && strlen($e) === 2 && dec('EUC-JP-MS', $e) === $u) {
            $want = $e;
        } elseif ($e !== false && strlen($e) === 1) {
            $want = $e;
        } else {
            for ($t = 0xA1; $t <= 0xFE && $want === null; $t++) {
                if (dec('EUC-JP-MS', "\xAD" . chr($t)) === $u) {
                    $want = "\xAD" . chr($t);
                }
            }
            if ($want === null && $e !== false && strlen($e) === 3 && dec('EUC-JP-MS', $e) === $u) {
                $want = $e;
            }
            if ($want === null && ($k = array_search($u, $ibm, true)) !== false) {
                $j = $k + 0x52;
                $want = "\x8F" . chr(0xF3 + intdiv($j, 94)) . chr(0xA1 + $j % 94);
            }
        }
    }
    if ($got !== $want) {
        fail(sprintf("U+%04X encodes as %s, the model says %s", $u, bin2hex((string)$got), bin2hex((string)$want)));
    }
}
$h = "/**\n" . $spdx
   . " *\n"
   . " * What glibc's EUC-JP-MS adds to EUC-JP. GENERATED -- do not hand-edit;\n"
   . " * re-cut it with `XDEBUG_MODE=off php build-aux/gen_eucjpms.php`.\n"
   . " *\n"
   . " * aEucJpMsIbm: the code points of 0x8FF3F3..0x8FF4FE in order.\n"
   . " */\n"
   . "static const sxu16 aEucJpMsIbm[106] = {\n";
foreach (array_chunk($ibm, 12) as $row) {
    $h .= "\t" . implode(',', array_map(fn($u) => sprintf('0x%04X', $u), $row)) . ",\n";
}
$h .= "};\n";
file_put_contents($out, $h);
fprintf(STDOUT, "%s: %d IBM cells\n", $out, count($ibm));
