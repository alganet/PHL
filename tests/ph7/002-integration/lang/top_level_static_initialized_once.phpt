--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static declared at the top level of a script is initialized once
--FILE--
<?php
echo "-- initialized once, kept across passes\n";
for ($i = 0; $i < 3; $i++) {
    static $s, $k = 10;
    echo "$s $k\n";
    $s++;
    $k++;
}
echo "$s $k\n";
echo "-- the name is bound to the static each time the statement runs\n";
for ($i = 0; $i < 3; $i++) {
    unset($n);
    static $n = 1;
    echo $n++, "\n";
}
$g = 'global';
static $g;
var_dump($g);
echo "-- a throwing initializer leaves it uninitialized for the next pass\n";
for ($i = 0; $i < 2; $i++) {
    try {
        static $t = $i ? 'second' : throw new Exception('first');
        var_dump($t);
    } catch (Exception $e) {
        echo $e->getMessage(), "\n";
    }
}
echo "-- eval'd code has statics of its own each time\n";
for ($i = 0; $i < 2; $i++) {
    eval('static $e = 0; echo $e++, "\n";');
}
?>
--EXPECT--
-- initialized once, kept across passes
 10
1 11
2 12
3 13
-- the name is bound to the static each time the statement runs
1
2
3
NULL
-- a throwing initializer leaves it uninitialized for the next pass
first
string(6) "second"
-- eval'd code has statics of its own each time
0
0
