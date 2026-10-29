--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A bare `yield` between a ternary's `?` and `:` is the yield, not a named-argument label
--FILE--
<?php
function g($c) {
    $r = $c ? yield : 'else';
    echo "got ", var_export($r, true), "\n";
}
foreach ([true, false] as $c) {
    $gen = g($c);
    var_dump($gen instanceof Generator);
    foreach ($gen as $k => $v) {
        var_dump($k, $v);
    }
}
$gen = g(true);
$gen->current();
$gen->send('sent');
function f($yield) { return $yield; }
echo f(yield: "a named argument called yield\n");
?>
--EXPECT--
bool(true)
int(0)
NULL
got NULL
bool(true)
got 'else'
got 'sent'
a named argument called yield
