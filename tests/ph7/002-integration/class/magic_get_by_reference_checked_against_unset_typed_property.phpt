--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference __get's answer for an unset typed property is held to its type
--FILE--
<?php
class Box {
    public $store = "5";
    public int $size;
    public function &__get($name) {
        echo "get $name\n";
        return $this->store;
    }
}
function show($v) { var_dump($v); }

$box = new Box;
unset($box->size);
var_dump($box->size);
var_dump($box->store);

$box->store = "many";
try {
    var_dump($box->size);
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
var_dump($box->store);

$box->store = "7";
show($box->size);
var_dump($box->store);
--EXPECT--
get size
int(5)
int(5)
get size
Value of type string returned from Box::__get() must be compatible with unset property Box::$size of type int
string(4) "many"
get size
int(7)
int(7)
