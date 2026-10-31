--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
global with a dynamic name keeps the name it was given
--FILE--
<?php
function sf($arg) {
    echo "called\n";
    return $arg . '';
}
function test() {
    global ${sf("a")}, ${str_repeat("b", 2)};
    var_dump($a, $bb);
    $a = 'changed';
}
$a = 42;
$bb = 'bee';
test();
test();
var_dump($a);
?>
--EXPECT--
called
int(42)
string(3) "bee"
called
string(7) "changed"
string(3) "bee"
string(7) "changed"
