--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: a long //IGNORE conversion loses what glibc's chunks and php's buffer lose
--SKIPIF--
<?php
// The rows are glibc's own tables and grammar, which PHL reproduces on every
// platform; a php over another iconv (libiconv on macOS and Windows) answers
// its library's, so only the oracle is skipped there.
if (function_exists('zend_version') && (!defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc')) {
    echo 'skip the oracle iconv is not glibc';
}
?>
--FILE--
<?php
/* glibc converts through its internal form 8160 characters at a time. When
 * //IGNORE dropped a character the target cannot hold inside such a chunk,
 * the call ends at the chunk's end with an illegal sequence, and php's loop
 * steps over the next input BYTE -- the character after the chunk is lost.
 * php's output buffer (the input's length plus 32, grown by that length) ends
 * a call too: ISO-2022-CN writes an SO again when its pair did not fit, and
 * ISO-2022-KR writes no more transliteration headers from the next call on
 * (nor past the first chunk). */
$t = function ($s, $cs) { $r = @iconv('UTF-8', "$cs//IGNORE", $s); return $r === false ? 'false' : strlen($r) . ':' . bin2hex(substr($r, -8)); };
$cases = [
    'first chunk' => "\u{20ac}" . str_repeat('a', 8159) . 'bcd',
    'shifted by one' => "\u{20ac}" . str_repeat('a', 8158) . 'bcd',
    'nothing dropped' => str_repeat('a', 8160) . 'bcd',
    'second chunk' => str_repeat('a', 8160) . 'b' . "\u{20ac}" . str_repeat('a', 8158) . 'xyz',
    'multibyte after' => "\u{20ac}" . str_repeat('a', 8159) . '中cd',
];
foreach (['ISO-8859-1', 'SJIS', 'ISO-2022-JP', 'UTF-16LE'] as $cs) foreach ($cases as $k => $s) echo "$cs $k: ", $t($s, $cs), "\n";
foreach ([8150, 8170, 16330] as $n) { $r = iconv('UTF-8', 'ISO-2022-KR//TRANSLIT', str_repeat("\u{1F600}", $n)); echo "KR $n: ", substr_count($r, "\x1b\$)C"), " headers, ", strlen($r), "\n"; }
foreach (["a中", "ab中"] as $u) { $r = iconv('UTF-8', 'ISO-2022-CN//IGNORE', str_repeat($u, 30)); echo "CN ", json_encode($u), ": ", substr_count($r, "\x0e\x0e"), " ", md5($r), "\n"; }
mt_srand(91); $pool = ['a', '中', 'é', "\u{1F600}", '日本', 'x', "\n", 'ｱ', "\u{20ac}", 'ß', '한', 'ж']; $o = '';
foreach (['ISO-8859-1', 'SJIS', 'ISO-2022-JP', 'ISO-2022-KR', 'ISO-2022-CN', 'BIG5', 'EUC-KR', 'UCS-2'] as $cs) for ($n = 0; $n < 3; $n++) {
    $v = ''; $len = mt_rand(8000, 30000); while (strlen($v) < $len) $v .= $pool[mt_rand(0, count($pool) - 1)];
    $r = @iconv('UTF-8', $cs . (mt_rand(0, 1) ? '//IGNORE' : '//TRANSLIT//IGNORE'), $v);
    $o .= $r === false ? 'false' : md5($r) . strlen($r);
}
echo "fuzz: ", md5($o), "\n";
--EXPECT--
ISO-8859-1 first chunk: 8161:6161616161616364
ISO-8859-1 shifted by one: 8160:6161616161616264
ISO-8859-1 nothing dropped: 8163:6161616161626364
ISO-8859-1 second chunk: 16321:616161616161797a
ISO-8859-1 multibyte after: 8161:6161616161616364
SJIS first chunk: 8161:6161616161616364
SJIS shifted by one: 8160:6161616161616264
SJIS nothing dropped: 8163:6161616161626364
SJIS second chunk: 16321:616161616161797a
SJIS multibyte after: 8161:6161616161616364
ISO-2022-JP first chunk: 8161:6161616161616364
ISO-2022-JP shifted by one: 8160:6161616161616264
ISO-2022-JP nothing dropped: 8163:6161616161626364
ISO-2022-JP second chunk: 16321:616161616161797a
ISO-2022-JP multibyte after: 8161:6161616161616364
UTF-16LE first chunk: 16326:6100620063006400
UTF-16LE shifted by one: 16324:6100620063006400
UTF-16LE nothing dropped: 16326:6100620063006400
UTF-16LE second chunk: 32646:6100780079007a00
UTF-16LE multibyte after: 16326:61002d4e63006400
KR 8150: 4662 headers, 43098
KR 8170: 4673 headers, 43202
KR 16330: 8161 headers, 81634
CN "a\u4e2d": 1 91ed3373ecabbbe920934bc2c105015d
CN "ab\u4e2d": 1 edf111667d5514a0cea28f062c88d608
fuzz: c5c2976fa48ddf7b41152eb6ac950993
