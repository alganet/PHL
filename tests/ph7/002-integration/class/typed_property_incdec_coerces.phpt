--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Incrementing a typed property applies the property type to the result
--FILE--
<?php
class Box {
    public string $s = "100";
    public int $i = 5;
    public float $f = 1.5;
}
$b = new Box;
$b->s++;
var_dump($b->s);
--$b->s;
var_dump($b->s);
var_dump(++$b->i, $b->f--);
$strict = tempnam(sys_get_temp_dir(), 'tid');
file_put_contents($strict, '<?php declare(strict_types=1);
$b = new Box;
try {
    $b->s++;
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
var_dump($b->s);
try {
    $x = --$b->s;
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
var_dump($b->s);
');
include $strict;
unlink($strict);
--EXPECT--
string(3) "101"
string(3) "100"
int(6)
float(1.5)
Cannot assign int to property Box::$s of type string
string(3) "100"
Cannot assign int to property Box::$s of type string
string(3) "100"
