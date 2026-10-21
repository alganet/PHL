--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's internal and input encodings follow default_charset and the *_encoding directives
--SKIPIF--
<?php if (!function_exists('mb_regex_encoding')) die('skip mbregex'); ?>
--FILE--
<?php
// mbstring's internal encoding follows internal_encoding, else default_charset,
// until a script names one; each change re-derives it (and the regex encoding,
// when the regex side knows the name), and a bad name warns.
set_error_handler(function ($no, $msg) {
    if (!(error_reporting() & $no)) return true;
    echo "W: $msg\n";
    return true;
});
$s = function ($label) { echo $label, ': ', mb_internal_encoding(), ' | ', mb_regex_encoding(), "\n"; };
$s('start');
var_dump(ini_get('internal_encoding'), ini_get('input_encoding'), ini_get('output_encoding'));
ini_set('default_charset', 'ISO-8859-1');  $s('default_charset latin');
var_dump(mb_strlen("\xC3\xA9"));
ini_set('default_charset', 'nope-x');      $s('default_charset bad');
ini_set('default_charset', '');            $s('default_charset empty');
ini_set('internal_encoding', 'EUC-JP');    $s('internal_encoding');
ini_set('default_charset', 'ISO-8859-1');  $s('default_charset under internal_encoding');
ini_set('internal_encoding', 'Windows-1252'); $s('regex keeps a name it lacks');
ini_set('internal_encoding', 'nope');      $s('internal_encoding bad');
ini_restore('internal_encoding');          $s('restored');
ini_alter('default_charset', 'UTF-8');     $s('ini_alter');
mb_regex_encoding('EUC-JP'); ini_set('internal_encoding', 'UTF-8'); $s('ini moves regex');
mb_internal_encoding('ASCII'); ini_set('default_charset', 'ISO-8859-1'); ini_set('internal_encoding', 'EUC-JP'); $s('named outright');
ini_set('internal_encoding', ''); ini_set('default_charset', 'UTF-8'); mb_internal_encoding('UTF-8');
// mb_parse_str() reads the input encoding from input_encoding, else default_charset
$p = function ($in, $q) { ini_set('input_encoding', $in); $r = []; $ok = mb_parse_str($q, $r); echo "$in $q ", var_export($ok, true), ' ', bin2hex(implode('|', $r)), "\n"; };
foreach (['UTF-8', 'ISO-8859-1', 'UTF-8,ISO-8859-1', 'ISO-8859-1, UTF-8', 'ASCII,UTF-8', 'auto', 'pass'] as $in) {
    foreach (['a=%C3%A9', 'a=%E9', 'a=%C3%A9&b=%E9', 'a=plain'] as $q) {
        $p($in, $q);
    }
}
ini_set('input_encoding', 'UTF-8,nope-l'); $p('UTF-8,nope-l', 'a=%E9');
ini_restore('input_encoding');
--EXPECT--
start: UTF-8 | UTF-8
string(0) ""
string(0) ""
string(0) ""
default_charset latin: ISO-8859-1 | ISO-8859-1
int(2)
W: ini_set(): Unknown encoding "nope-x" in ini setting
W: ini_set(): INI setting contains invalid encoding "nope-x"
default_charset bad: UTF-8 | ISO-8859-1
default_charset empty: UTF-8 | UTF-8
internal_encoding: EUC-JP | EUC-JP
default_charset under internal_encoding: EUC-JP | EUC-JP
regex keeps a name it lacks: Windows-1252 | EUC-JP
W: ini_set(): Unknown encoding "nope" in ini setting
internal_encoding bad: UTF-8 | EUC-JP
restored: ISO-8859-1 | ISO-8859-1
ini_alter: UTF-8 | UTF-8
ini moves regex: UTF-8 | UTF-8
named outright: ASCII | UTF-8
UTF-8 a=%C3%A9 true c3a9
UTF-8 a=%E9 true 3f
UTF-8 a=%C3%A9&b=%E9 true c3a97c3f
UTF-8 a=plain true 706c61696e
ISO-8859-1 a=%C3%A9 true c383c2a9
ISO-8859-1 a=%E9 true c3a9
ISO-8859-1 a=%C3%A9&b=%E9 true c383c2a97cc3a9
ISO-8859-1 a=plain true 706c61696e
UTF-8,ISO-8859-1 a=%C3%A9 true c3a9
UTF-8,ISO-8859-1 a=%E9 true c3a9
UTF-8,ISO-8859-1 a=%C3%A9&b=%E9 true c383c2a97cc3a9
UTF-8,ISO-8859-1 a=plain true 706c61696e
ISO-8859-1, UTF-8 a=%C3%A9 true c3a9
ISO-8859-1, UTF-8 a=%E9 true c3a9
ISO-8859-1, UTF-8 a=%C3%A9&b=%E9 true c383c2a97cc3a9
ISO-8859-1, UTF-8 a=plain true 706c61696e
ASCII,UTF-8 a=%C3%A9 true c3a9
ASCII,UTF-8 a=%E9 true 3f
ASCII,UTF-8 a=%C3%A9&b=%E9 true c3a97c3f
ASCII,UTF-8 a=plain true 706c61696e
auto a=%C3%A9 true c3a9
auto a=%E9 true 3f
auto a=%C3%A9&b=%E9 true c3a97c3f
auto a=plain true 706c61696e
pass a=%C3%A9 true c3a9
pass a=%E9 true e9
pass a=%C3%A9&b=%E9 true c3a97ce9
pass a=plain true 706c61696e
W: ini_set(): INI setting contains invalid encoding "nope-l"
W: ini_set(): INI setting contains invalid encoding "nope-l"
UTF-8,nope-l a=%E9 true e9
