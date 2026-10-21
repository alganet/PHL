--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_regex_encoding() takes the regex engine's names, not the encoding list's
--SKIPIF--
<?php if (!function_exists('mb_regex_encoding')) die('skip mbregex'); ?>
--FILE--
<?php
// mb_regex_encoding() takes the names of the REGEX engine's own table, not the
// encoding list: `latin1`, `cp1252`, `8bit` and UCS-2 are refused, `UJIS` and
// `CP932` are taken, and the answer is the row's first name.
$names = ['UTF-8', 'utf8', 'UTF8', 'EUC-JP', 'eucjp', 'X-EUC-JP', 'UJIS', 'EUCJP-WIN', 'EUC', 'EUC_JP',
    'SJIS', 'cp932', 'MS932', 'SHIFT_JIS', 'SJIS-WIN', 'Windows-31J', 'SHIFT-JIS', 'x-sjis',
    'ISO-8859-1', 'ISO8859-1', 'latin1', 'ASCII', 'us-ascii', 'US_ASCII', 'ISO646', 'us', 'csASCII',
    '8bit', 'binary', 'Windows-1252', 'cp1252', 'UCS-2', 'UCS-2BE', 'UCS-2LE', 'UNICODE', 'nope', ''];
foreach ($names as $n) {
    try { mb_regex_encoding('UTF-8'); mb_regex_encoding($n); echo "$n => ", mb_regex_encoding(), "\n"; }
    catch (Throwable $t) { echo "$n => ", get_class($t), ': ', $t->getMessage(), "\n"; }
}
--EXPECT--
UTF-8 => UTF-8
utf8 => UTF-8
UTF8 => UTF-8
EUC-JP => EUC-JP
eucjp => EUC-JP
X-EUC-JP => EUC-JP
UJIS => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "UJIS" given
EUCJP-WIN => EUC-JP
EUC => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "EUC" given
EUC_JP => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "EUC_JP" given
SJIS => SJIS
cp932 => SJIS
MS932 => SJIS
SHIFT_JIS => SJIS
SJIS-WIN => SJIS
Windows-31J => SJIS
SHIFT-JIS => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "SHIFT-JIS" given
x-sjis => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "x-sjis" given
ISO-8859-1 => ISO-8859-1
ISO8859-1 => ISO-8859-1
latin1 => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "latin1" given
ASCII => ASCII
us-ascii => ASCII
US_ASCII => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "US_ASCII" given
ISO646 => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "ISO646" given
us => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "us" given
csASCII => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "csASCII" given
8bit => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "8bit" given
binary => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "binary" given
Windows-1252 => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "Windows-1252" given
cp1252 => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "cp1252" given
UCS-2 => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "UCS-2" given
UCS-2BE => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "UCS-2BE" given
UCS-2LE => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "UCS-2LE" given
UNICODE => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "UNICODE" given
nope => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "nope" given
 => ValueError: mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "" given
