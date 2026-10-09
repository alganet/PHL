--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A subclass's overrides are judged in the parent's method-table order
--DESCRIPTION--
php judges a child's overrides walking the PARENT's function table: each class's
own declarations, then its traits (an alias ahead of the method it was made
from), then what it inherited, then its interfaces. That is the order a class
overriding several tentative return types hears its deprecations in, and the
first incompatible override is the one the fatal names. Each class sits in a
branch so that both engines link it where its statement runs.
--INI--
error_reporting=-1
display_errors=1
log_errors=0
--FILE--
<?php
echo "start\n";
if (true) {
    class OtIter extends ArrayIterator {
        function valid() {}
        function next() {}
        function key() {}
        function current() {}
        function rewind() {}
        function count() {}
    }
    class OtRec extends RecursiveArrayIterator {
        function valid() {}
        function getChildren() {}
        function hasChildren() {}
    }
    class OtGrand extends OtIter {
        function next() {}
        function key() {}
    }
    trait OtN { function n1(): int { return 1; } }
    trait OtT { use OtN; function t1(): int { return 1; } function t2(): int { return 1; } }
    interface OtI { function i1(): int; function i2(): int; }
    abstract class OtG { function g1(): int { return 1; } function g2(): int { return 1; } }
    abstract class OtP extends OtG implements OtI {
        use OtT { t1 as z; }
        function p2(): int { return 1; }
        function p1(): int { return 1; }
    }
    class OtC extends OtP {
        function i2(): string {}
        function g2(): string {}
        function n1(): string {}
        function t2(): string {}
    }
}
echo "unreached\n";
--EXPECTF--
start

Deprecated: Return type of OtIter::count() should either be compatible with ArrayIterator::count(): int, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 10

Deprecated: Return type of OtIter::rewind() should either be compatible with ArrayIterator::rewind(): void, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 9

Deprecated: Return type of OtIter::current() should either be compatible with ArrayIterator::current(): mixed, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 8

Deprecated: Return type of OtIter::key() should either be compatible with ArrayIterator::key(): string|int|null, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 7

Deprecated: Return type of OtIter::next() should either be compatible with ArrayIterator::next(): void, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 6

Deprecated: Return type of OtIter::valid() should either be compatible with ArrayIterator::valid(): bool, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 5

Deprecated: Return type of OtRec::hasChildren() should either be compatible with RecursiveArrayIterator::hasChildren(): bool, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 15

Deprecated: Return type of OtRec::getChildren() should either be compatible with RecursiveArrayIterator::getChildren(): ?RecursiveArrayIterator, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 14

Deprecated: Return type of OtRec::valid() should either be compatible with ArrayIterator::valid(): bool, or the #[\ReturnTypeWillChange] attribute should be used to temporarily suppress the notice in %s on line 13

Fatal error: Declaration of OtC::t2(): string must be compatible with OtP::t2(): int in %s on line 34
Stack trace:
#0 {main}
