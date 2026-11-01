--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A string offset of a temporary, or one passed to a builtin, is refused as a reference argument
--FILE--
<?php
function word() { return "xy"; }
function takeRef(&$a) { $a = "Z"; }
$s = "abc";
eval('function evalRef(&$a) {}');
foreach ([
    fn() => takeRef(word()[0]),
    fn() => takeRef(chr(65)[0]),
    fn() => evalRef(word()[1]),
    fn() => preg_match("/a/", "a", $s[0]),
] as $call) {
    try {
        $call();
        echo "no error\n";
    } catch (Error $e) {
        echo $e->getMessage(), "\n";
    }
}
var_dump($s, strlen($s[0]));
--EXPECT--
Cannot create references to/from string offsets
Cannot create references to/from string offsets
Cannot create references to/from string offsets
Cannot create references to/from string offsets
string(3) "abc"
int(1)
