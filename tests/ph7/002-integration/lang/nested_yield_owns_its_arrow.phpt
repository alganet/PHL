--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A yield nested in a yield's value takes the next => as its own key
--FILE--
<?php
function pairs() {
    $outer = yield yield 'inner' => yield 'deepest' => 'value';
    echo "outer got $outer\n";
    $list = [yield 'first' => yield 'second' => 'v2'];
    var_dump($list);
}
$gen = pairs();
for ($gen->rewind(), $sent = 1; $gen->valid(); $gen->send("s$sent"), $sent++) {
    echo var_export($gen->key(), true), " => ", var_export($gen->current(), true), "\n";
}
--EXPECT--
'deepest' => 'value'
'inner' => 's1'
0 => 's2'
outer got s3
'second' => 'v2'
'first' => 's4'
array(1) {
  [0]=>
  string(2) "s5"
}
