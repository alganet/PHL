--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A user override of an internal method's tentative return type is deprecated
--DESCRIPTION--
Most internal interface and SPL methods declare a TENTATIVE return type. An
override that leaves it out, or declares one that is not covariant with it, is
not refused the way a declared return type would refuse it: php raises an
E_DEPRECATED at the override's line, naming both declarations, unless the
override carries #[\ReturnTypeWillChange]. Each class sits in a branch so that
both engines link it where its statement runs, after the first echo. An
interface's methods are judged in the interface's own order.
--INI--
error_reporting=-1
display_errors=1
log_errors=0
--FILE--
<?php
echo "start\n";
if (true) {
    class TrCount implements Countable { function count() { return 1; } }
    class TrNarrow implements Countable { function count(): string { return ""; } }
    class TrFits implements Countable { function count(): int { return 1; } }
    class TrWill implements Countable { #[\ReturnTypeWillChange] function count() { return 1; } }
    class TrAccess implements ArrayAccess {
        #[\ReturnTypeWillChange] function offsetGet($o) {}
        function offsetSet($o, $v) {}
        function offsetExists($o) {}
        function offsetUnset($o) {}
    }
    class TrIter extends ArrayIterator { function getFlags(): ?int { return 0; } }
    class TrSeek extends ArrayIterator { function seek($o) {} }
    class TrAgg implements IteratorAggregate { function getIterator(): array { return []; } }
    class TrAggOk implements IteratorAggregate { function getIterator(): Iterator { return new ArrayIterator([]); } }
    class TrDate extends DateTime { function modify($m) { return $this; } }
    class TrBase implements Countable { #[\ReturnTypeWillChange] function count() { return 1; } }
    class TrSub extends TrBase { function count() { return 2; } }
    trait TrTrait { function count() { return 1; } }
    class TrUses implements Countable { use TrTrait; }
}
echo "end\n";
?>
--EXPECTF--
start

Deprecated: Return type of TrCount::count() should either be compatible with Countable::count(): int, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 4

Deprecated: Return type of TrNarrow::count(): string should either be compatible with Countable::count(): int, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 5

Deprecated: Return type of TrAccess::offsetExists($o) should either be compatible with ArrayAccess::offsetExists(mixed $offset): bool, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 11

Deprecated: Return type of TrAccess::offsetSet($o, $v) should either be compatible with ArrayAccess::offsetSet(mixed $offset, mixed $value): void, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 10

Deprecated: Return type of TrAccess::offsetUnset($o) should either be compatible with ArrayAccess::offsetUnset(mixed $offset): void, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 12

Deprecated: Return type of TrIter::getFlags(): ?int should either be compatible with ArrayIterator::getFlags(): int, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 14

Deprecated: Return type of TrSeek::seek($o) should either be compatible with ArrayIterator::seek(int $offset): void, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 15

Deprecated: Return type of TrAgg::getIterator(): array should either be compatible with IteratorAggregate::getIterator(): Traversable, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 16

Deprecated: Return type of TrDate::modify($m) should either be compatible with DateTime::modify(string $modifier): DateTime, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 18

Deprecated: Return type of TrUses::count() should either be compatible with Countable::count(): int, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 21
end
