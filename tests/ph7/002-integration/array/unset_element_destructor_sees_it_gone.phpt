--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unset element's destructor sees the array without it
--FILE--
<?php
class Foo {
    public $array;
    public function __destruct() {
        var_dump(count($this->array[0]));
        var_dump($this->array[0]);
    }
}
$array = [[new Foo]];
$array[0][0]->array =& $array;
unset($array[0][0]);

class Counter {
    function __construct(public string $key) {}
    function __destruct() {
        global $list;
        echo "destructing {$this->key}, the list has ", count($list), ": ", implode(',', array_keys($list)), "\n";
    }
}
$list = ['a' => new Counter('a'), 'b' => new Counter('b'), 'c' => new Counter('c')];
unset($list['b']);
unset($list['a']);
echo "done\n";
?>
--EXPECT--
int(0)
array(0) {
}
destructing b, the list has 2: a,c
destructing a, the list has 1: c
done
destructing c, the list has 1: c
