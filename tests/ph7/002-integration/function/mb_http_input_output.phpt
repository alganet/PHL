--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_http_input() and mb_http_output() report and set the HTTP encodings
--SKIPIF--
<?php if (!function_exists('mb_strlen')) die('skip mbstring'); ?>
--FILE--
<?php
// mb_http_input() answers what the last mb_parse_str() identified and the
// input LIST; mb_http_output() follows output_encoding/default_charset until a
// script sets it, takes "pass" spelled exactly (a prefix of it is no name since php 8.5.13), and then stays put.
set_error_handler(function ($no, $msg) { echo "W: $msg\n"; return true; });
$t = function ($label, $f) { echo $label, ': '; try { echo json_encode($f()); } catch (Throwable $t) { echo get_class($t), ': ', $t->getMessage(); } echo "\n"; };
$t('start', fn() => [mb_http_output(), mb_http_input(), mb_http_input('I'), mb_http_input('L')]);
foreach (['G', 'P', 'C', 'S', 'g', 'p', 'c', 's', 'i', 'l', 'x', '', 'GG', "G\0"] as $k) $t("type " . json_encode($k), fn() => mb_http_input($k));
$t('parse', function () { $r = []; mb_parse_str('a=1', $r); return mb_http_input(); });
$t('parse empty', function () { $r = []; mb_parse_str('', $r); return mb_http_input(); });
ini_set('input_encoding', 'pass'); $t('parse pass', function () { $r = []; mb_parse_str('a=1', $r); return [mb_http_input(), mb_http_input('I'), mb_http_input('L')]; });
ini_set('input_encoding', 'ISO-8859-1,UTF-8'); $t('parse detect', function () { $r = []; mb_parse_str('a=%C3%A9', $r); return [mb_http_input(), mb_http_input('I'), mb_http_input('L')]; });
ini_set('input_encoding', 'auto'); $t('auto list', fn() => [mb_http_input('I'), mb_http_input('L')]);
ini_restore('input_encoding');
ini_set('default_charset', 'ISO-8859-1'); $t('follows', fn() => [mb_http_output(), mb_http_input('I')]);
ini_set('output_encoding', 'EUC-JP'); $t('output_encoding', fn() => mb_http_output());
ini_set('output_encoding', 'nope'); $t('bad output_encoding', fn() => mb_http_output());
ini_set('output_encoding', 'pass'); $t('pass output_encoding', fn() => mb_http_output()); ini_set('output_encoding', 'pa'); $t('prefix output_encoding', fn() => mb_http_output()); ini_set('output_encoding', 'UTF-8');
ini_set('output_encoding', '');
foreach (['latin1', 'pass', 'PASS', 'pa', 'p', 'passx', 'nope', '', "UTF-8\0x", 'utf8'] as $n) $t("set " . json_encode($n), fn() => [mb_http_output($n), mb_http_output()]);
ini_set('default_charset', 'EUC-JP'); $t('latched', fn() => mb_http_output());
ini_set('default_charset', 'UTF-8');
echo new ReflectionFunction('mb_http_input'), new ReflectionFunction('mb_http_output');
--EXPECT--
start: ["UTF-8",false,["UTF-8"],"UTF-8"]
type "G": false
type "P": false
type "C": false
type "S": false
type "g": false
type "p": false
type "c": false
type "s": false
type "i": ["UTF-8"]
type "l": "UTF-8"
type "x": ValueError: mb_http_input(): Argument #1 ($type) must be one of "G", "P", "C", "S", "I", or "L"
type "": ValueError: mb_http_input(): Argument #1 ($type) must be one of "G", "P", "C", "S", "I", or "L"
type "GG": ValueError: mb_http_input(): Argument #1 ($type) must be one of "G", "P", "C", "S", "I", or "L"
type "G\u0000": ValueError: mb_http_input(): Argument #1 ($type) must be one of "G", "P", "C", "S", "I", or "L"
parse: "UTF-8"
parse empty: false
parse pass: ["pass",["pass"],"pass"]
parse detect: ["UTF-8",["ISO-8859-1","UTF-8"],"ISO-8859-1,UTF-8"]
auto list: [["ASCII","UTF-8"],"ASCII,UTF-8"]
follows: ["ISO-8859-1",["ISO-8859-1"]]
output_encoding: "EUC-JP"
bad output_encoding: "EUC-JP"
pass output_encoding: "pass"
prefix output_encoding: "pass"
set "latin1": [true,"ISO-8859-1"]
set "pass": [true,"pass"]
set "PASS": ValueError: mb_http_output(): Argument #1 ($encoding) must be a valid encoding, "PASS" given
set "pa": ValueError: mb_http_output(): Argument #1 ($encoding) must be a valid encoding, "pa" given
set "p": ValueError: mb_http_output(): Argument #1 ($encoding) must be a valid encoding, "p" given
set "passx": ValueError: mb_http_output(): Argument #1 ($encoding) must be a valid encoding, "passx" given
set "nope": ValueError: mb_http_output(): Argument #1 ($encoding) must be a valid encoding, "nope" given
set "": ValueError: mb_http_output(): Argument #1 ($encoding) must be a valid encoding, "" given
set "UTF-8\u0000x": ValueError: mb_http_output(): Argument #1 ($encoding) must not contain any null bytes
set "utf8": [true,"UTF-8"]
latched: "UTF-8"
Function [ <internal:mbstring> function mb_http_input ] {

  - Parameters [1] {
    Parameter #0 [ <optional> ?string $type = null ]
  }
  - Return [ array|string|false ]
}
Function [ <internal:mbstring> function mb_http_output ] {

  - Parameters [1] {
    Parameter #0 [ <optional> ?string $encoding = null ]
  }
  - Return [ string|bool ]
}
