--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_detect_encoding() with $strict left out under mbstring.strict_detection=1: a string every candidate reads with an error is false, as with $strict = true
--INI--
mbstring.strict_detection=1
--FILE--
<?php
// $strict left out takes mbstring.strict_detection; passing it overrides the setting.
$rows = ["\xc3", "\xff", "ab", "\xc3\xa9", "", "\xe9"];
foreach ([null, 'ASCII,UTF-8', 'UTF-8,ISO-8859-1', ['ASCII', 'UTF-8', 'Windows-1252']] as $l) {
    foreach ($rows as $s) {
        echo bin2hex($s), ' ', json_encode($l), ' => ',
            var_export(mb_detect_encoding($s, $l), true), ' ',
            var_export(mb_detect_encoding($s, $l, false), true), ' ',
            var_export(mb_detect_encoding($s, $l, true), true), "\n";
    }
}
echo "-- toggled at run time\n";
ini_set('mbstring.strict_detection', ini_get('mbstring.strict_detection') ? '0' : '1');
var_dump(ini_get('mbstring.strict_detection'), mb_detect_encoding("\xc3", 'ASCII,UTF-8'), mb_detect_encoding("\xc3"));
--EXPECT--
c3 null => false 'ASCII' false
ff null => false 'ASCII' false
6162 null => 'ASCII' 'ASCII' 'ASCII'
c3a9 null => 'UTF-8' 'UTF-8' 'UTF-8'
 null => 'ASCII' 'ASCII' 'ASCII'
e9 null => false 'ASCII' false
c3 "ASCII,UTF-8" => false 'ASCII' false
ff "ASCII,UTF-8" => false 'ASCII' false
6162 "ASCII,UTF-8" => 'ASCII' 'ASCII' 'ASCII'
c3a9 "ASCII,UTF-8" => 'UTF-8' 'UTF-8' 'UTF-8'
 "ASCII,UTF-8" => 'ASCII' 'ASCII' 'ASCII'
e9 "ASCII,UTF-8" => false 'ASCII' false
c3 "UTF-8,ISO-8859-1" => 'ISO-8859-1' 'ISO-8859-1' 'ISO-8859-1'
ff "UTF-8,ISO-8859-1" => 'ISO-8859-1' 'ISO-8859-1' 'ISO-8859-1'
6162 "UTF-8,ISO-8859-1" => 'UTF-8' 'UTF-8' 'UTF-8'
c3a9 "UTF-8,ISO-8859-1" => 'UTF-8' 'UTF-8' 'UTF-8'
 "UTF-8,ISO-8859-1" => 'UTF-8' 'UTF-8' 'UTF-8'
e9 "UTF-8,ISO-8859-1" => 'ISO-8859-1' 'ISO-8859-1' 'ISO-8859-1'
c3 ["ASCII","UTF-8","Windows-1252"] => 'Windows-1252' 'Windows-1252' 'Windows-1252'
ff ["ASCII","UTF-8","Windows-1252"] => 'Windows-1252' 'Windows-1252' 'Windows-1252'
6162 ["ASCII","UTF-8","Windows-1252"] => 'ASCII' 'ASCII' 'ASCII'
c3a9 ["ASCII","UTF-8","Windows-1252"] => 'UTF-8' 'UTF-8' 'UTF-8'
 ["ASCII","UTF-8","Windows-1252"] => 'ASCII' 'ASCII' 'ASCII'
e9 ["ASCII","UTF-8","Windows-1252"] => 'Windows-1252' 'Windows-1252' 'Windows-1252'
-- toggled at run time
string(1) "0"
string(5) "ASCII"
string(5) "ASCII"
