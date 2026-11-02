--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Destroying a generator closes the generator it delegates to only when it held the last reference
--FILE--
<?php
function inner() {
    try {
        echo "inner start\n";
        yield 42;
        yield 43;
    } finally {
        echo "inner finally\n";
    }
}
function outer($g) {
    try {
        yield from $g;
    } finally {
        echo "outer finally\n";
    }
}
function outerOwn() {
    try {
        yield from inner();
    } finally {
        echo "outerOwn finally\n";
    }
}
// the program still holds the inner generator: it stays suspended
$g = inner();
$o = outer($g);
var_dump($o->current());
unset($o);
echo "-- after the first outer\n";
var_dump($g->valid(), $g->current());
$o = outer($g);
var_dump($o->current());
$o->next();
var_dump($o->current());
unset($o, $g);
echo "-- the outer's parameter is the other holder\n";
$o = outer(inner());
$o->current();
unset($o);
echo "-- the outer's link is the only holder\n";
$o = outerOwn();
$o->current();
unset($o);
echo "done\n";
?>
--EXPECT--
inner start
int(42)
outer finally
-- after the first outer
bool(true)
int(42)
int(42)
int(43)
outer finally
inner finally
-- the outer's parameter is the other holder
inner start
outer finally
inner finally
-- the outer's link is the only holder
inner start
inner finally
outerOwn finally
done
