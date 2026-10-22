--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_convert_encoding() under mbstring.strict_detection: a string no candidate reads without error is "Unable to detect character encoding" -- false for a string, the element dropped from an array
--INI--
mbstring.strict_detection=1
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "warning: $msg\n"; return true; });
$h = function ($v) use (&$h) { return is_array($v) ? array_combine(array_map('bin2hex', array_map('strval', array_keys($v))), array_map($h, $v)) : (is_string($v) ? bin2hex($v) : var_export($v, true)); };
// strings
foreach (["\xe9", "\xc3\xa9", "abc", "", "\xc3"] as $s) {
    foreach (['UTF-8,ISO-8859-1', 'ASCII,UTF-8', 'auto', 'ISO-8859-1', '8bit', 'UTF-8,8bit', null] as $l) {
        echo bin2hex($s), ' ', var_export($l, true), ' => ', json_encode($h(mb_convert_encoding($s, 'UTF-8', $l))), "\n";
    }
}
// arrays: per-element detection, keys converted
echo json_encode($h(mb_convert_encoding(["\xe9", "\xc3\xa9", "k\xe9" => ["\xe9x", "n" => null, 1, 1.5, true]], 'UTF-8', 'UTF-8,ISO-8859-1'))), "\n";
echo json_encode($h(mb_convert_encoding(["\xe9" => 'a', "\xc3\xa9" => 'b'], 'UTF-8', 'UTF-8,ISO-8859-1'))), "\n";
echo json_encode($h(mb_convert_encoding(["\xe9" => 'a', "\xc3\xa9" => 'b'], 'UTF-8', 'ISO-8859-1'))), "\n";
// objects and resources are refused, elements dropped
$o = new stdClass;
echo json_encode($h(mb_convert_encoding(['a', $o, 'b', STDIN, 'c'], 'UTF-8', 'UTF-8'))), "\n";
// a reference is read through
$x = "\xe9"; $ra = [&$x];
$c = mb_convert_encoding($ra, 'UTF-8', 'ISO-8859-1'); $c[0] = 'changed'; echo bin2hex($x), "\n";
// recursion
$r = ['x']; $r[] = &$r;
echo json_encode($h(mb_convert_encoding($r, 'UTF-8', 'UTF-8'))), "\n";
// 8bit-only lists
foreach (['8bit,binary', ['8bit', 'binary'], 'binary', '8bit,ISO-8859-1'] as $l) {
    try { echo json_encode($h(mb_convert_encoding("\xe9", 'UTF-8', $l))), "\n"; }
    catch (ValueError $e) { echo $e->getMessage(), "\n"; }
}
echo json_encode($h(mb_convert_encoding([], 'UTF-8', 'UTF-8,ISO-8859-1'))), "\n";
echo json_encode($h(mb_convert_encoding(123, 'UTF-8'))), "\n";
--EXPECT--
e9 'UTF-8,ISO-8859-1' => "c3a9"
e9 'ASCII,UTF-8' => warning: mb_convert_encoding(): Unable to detect character encoding
"false"
e9 'auto' => warning: mb_convert_encoding(): Unable to detect character encoding
"false"
e9 'ISO-8859-1' => "c3a9"
e9 '8bit' => "c3a9"
e9 'UTF-8,8bit' => "3f"
e9 NULL => "3f"
c3a9 'UTF-8,ISO-8859-1' => "c3a9"
c3a9 'ASCII,UTF-8' => "c3a9"
c3a9 'auto' => "c3a9"
c3a9 'ISO-8859-1' => "c383c2a9"
c3a9 '8bit' => "c383c2a9"
c3a9 'UTF-8,8bit' => "c3a9"
c3a9 NULL => "c3a9"
616263 'UTF-8,ISO-8859-1' => "616263"
616263 'ASCII,UTF-8' => "616263"
616263 'auto' => "616263"
616263 'ISO-8859-1' => "616263"
616263 '8bit' => "616263"
616263 'UTF-8,8bit' => "616263"
616263 NULL => "616263"
 'UTF-8,ISO-8859-1' => ""
 'ASCII,UTF-8' => ""
 'auto' => ""
 'ISO-8859-1' => ""
 '8bit' => ""
 'UTF-8,8bit' => ""
 NULL => ""
c3 'UTF-8,ISO-8859-1' => "c383"
c3 'ASCII,UTF-8' => warning: mb_convert_encoding(): Unable to detect character encoding
"false"
c3 'auto' => warning: mb_convert_encoding(): Unable to detect character encoding
"false"
c3 'ISO-8859-1' => "c383"
c3 '8bit' => "c383"
c3 'UTF-8,8bit' => "3f"
c3 NULL => "3f"
{"30":"c3a9","31":"c3a9","6bc3a9":{"30":"c3a978","6e":"NULL","31":"1","32":"1.5","33":"true"}}
{"c3a9":"61"}
{"c3a9":"61","c383c2a9":"62"}
warning: mb_convert_encoding(): Object is not supported
warning: mb_convert_encoding(): Object is not supported
{"30":"61","32":"62","34":"63"}
e9
warning: mb_convert_encoding(): Cannot convert recursively referenced values
{"30":"78","31":[]}
mb_convert_encoding(): Argument #3 ($from_encoding) must specify at least one encoding
mb_convert_encoding(): Argument #3 ($from_encoding) must specify at least one encoding
"c3a9"
"c3a9"
[]
"313233"
