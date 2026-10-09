--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An interface the parent already implements does not judge an override a second time
--DESCRIPTION--
php drops an interface the class lists when its parent already implements it,
reached directly, through an ancestor or through interface inheritance: the
override is judged once, against the parent's method, by the inheritance
check. Listing Countable beside ArrayIterator therefore deprecates count()'s
missing tentative return type once, not once for the parent and again for the
interface. An interface that is NEW to the class is still judged, even when it
only inherits a method the parent declares (DupNew hears it twice in both
engines). Each class sits in a branch so that both engines link it where its
statement runs, after the first echo.
--INI--
error_reporting=-1
display_errors=1
log_errors=0
--FILE--
<?php
echo "start\n";
if (true) {
    interface DupSub extends Countable {}
    class DupDirect extends ArrayIterator implements Countable { function count() { return 1; } }
    abstract class DupAbs implements Countable {}
    class DupAbsSub extends DupAbs implements Countable { function count() { return 1; } }
    abstract class DupViaSub implements DupSub {}
    class DupViaSubChild extends DupViaSub implements Countable { function count() { return 1; } }
    class DupTwo extends ArrayIterator implements Countable, Iterator {
        function count() { return 1; }
        function current(): mixed { return 1; }
        function key() { return 1; }
    }
    class DupNew extends ArrayIterator implements DupSub, Countable { function count() { return 1; } }
}
echo "end\n";
?>
--EXPECTF--
start

Deprecated: Return type of DupDirect::count() should either be compatible with ArrayIterator::count(): int, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 5

Deprecated: Return type of DupAbsSub::count() should either be compatible with Countable::count(): int, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 7

Deprecated: Return type of DupViaSubChild::count() should either be compatible with Countable::count(): int, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 9

Deprecated: Return type of DupTwo::count() should either be compatible with ArrayIterator::count(): int, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 11

Deprecated: Return type of DupTwo::key() should either be compatible with ArrayIterator::key(): string|int|null, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 13

Deprecated: Return type of DupNew::count() should either be compatible with ArrayIterator::count(): int, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 15

Deprecated: Return type of DupNew::count() should either be compatible with Countable::count(): int, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 15
end
