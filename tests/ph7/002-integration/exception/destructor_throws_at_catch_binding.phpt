--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A destructor run by binding the catch variable throws before the catch body
--FILE--
<?php
class Loud {
    function __construct(public string $name) {}
    function __destruct() { throw new Exception("from {$this->name}'s destructor"); }
}
function plain() {
    $e = new Loud('plain');
    try {
        throw new Exception('first');
    } catch (Exception $e) {               // binding $e destroys Loud, which throws
        echo "catch body never runs\n";
    }
    echo "not reached\n";
}
function withFinally() {
    $e = new Loud('withFinally');
    try {
        throw new Exception('first');
    } catch (Exception $e) {
        echo "catch body never runs\n";
    } finally {
        echo "finally still runs\n";
    }
}
function generator() {
    $e = new Loud('generator');
    try {
        throw new Exception('first');
    } catch (Exception $e) {
        echo "catch body never runs\n";
    }
    yield 1;
}
foreach (['plain', 'withFinally'] as $f) {
    try {
        $f();
    } catch (Exception $x) {
        echo "caught: ", $x->getMessage(), " (line ", $x->getTrace()[0]['line'], ")\n";
    }
}
try {
    foreach (generator() as $v) {}
} catch (Exception $x) {
    echo "caught: ", $x->getMessage(), "\n";
}
?>
--EXPECT--
caught: from plain's destructor (line 10)
finally still runs
caught: from withFinally's destructor (line 19)
caught: from generator's destructor
