--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Overrides of native methods that widen what the parent accepts still compile
--DESCRIPTION--
The other face of judging a native parent's signature: an untyped parameter,
a wider type, an extra optional parameter, a variadic tail and an exact
restatement are all compatible, and the default php's stub spells as a class
constant reflects as one.
--FILE--
<?php
class OkIter extends ArrayIterator {
    public function offsetGet($key): mixed { return "got $key"; }
    public function offsetSet(mixed $key, mixed $value, int $extra = 0): void {}
    public function seek(int|string $offset, ...$more): void {}
}
class OkCount implements Countable { public function count(int $mode = COUNT_NORMAL): int { return 7; } }
class OkRefl extends ReflectionClass { public function newInstance(...$args): object { return new stdClass; } }
class OkSer extends ArrayObject { public function __serialize(): array { return ['k' => 1]; } }
abstract class OkDoc extends DOMDocument { public function createElement(string $localName, string $value = "", ...$rest): DOMElement|false { return false; } }
$i = new OkIter([1]);
echo $i[5], "\n";
echo count(new OkCount), "\n";
var_dump((new OkRefl('stdClass'))->newInstance(1, 2) instanceof stdClass);
var_dump((new OkSer)->__serialize());
echo new ReflectionParameter(['DateTimeZone', 'listIdentifiers'], 0), "\n";
var_dump((new ReflectionParameter(['DateTimeZone', 'listIdentifiers'], 0))->getDefaultValue());
?>
--EXPECT--
got 5
7
bool(true)
array(1) {
  ["k"]=>
  int(1)
}
Parameter #0 [ <optional> int $timezoneGroup = DateTimeZone::ALL ]
int(2047)
