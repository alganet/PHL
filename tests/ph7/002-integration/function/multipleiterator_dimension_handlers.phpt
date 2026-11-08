--TEST--
MultipleIterator answers $mi[$iterator] through php's storage handlers, gated by the flags word they share
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
function attempt(string $what, callable $f) {
    try { $r = $f(); echo $what, ': ', json_encode($r), "\n"; }
    catch (Throwable $e) { echo $what, ': ', get_class($e), ': ', $e->getMessage(), "\n"; }
}
foreach ([0, MultipleIterator::MIT_NEED_ALL, MultipleIterator::MIT_KEYS_ASSOC, 4] as $flags) {
    echo "== flags $flags\n";
    $mi = new MultipleIterator(MultipleIterator::MIT_NEED_ANY);
    $mi->setFlags($flags);
    $a = new ArrayIterator([1, 2]);
    $b = new ArrayIterator([3]);
    $mi->attachIterator($b, 'b');
    attempt('write iterator', function () use ($mi, $a) { $mi[$a] = 'a'; return $mi->countIterators(); });
    attempt('write stdClass', function () use ($mi) { $mi[new stdClass] = 1; });
    attempt('write aggregate', function () use ($mi) { $mi[new ArrayObject([])] = 1; });
    attempt('write string key', function () use ($mi) { $mi['k'] = 1; });
    attempt('append', function () use ($mi) { $mi[] = 1; });
    attempt('read attached', fn() => $mi[$b]);
    attempt('read missing', fn() => $mi[new ArrayIterator([])]);
    attempt('read string key', fn() => $mi['k']);
    attempt('isset attached', fn() => isset($mi[$b]));
    attempt('isset missing', fn() => isset($mi[new ArrayIterator([])]));
    attempt('empty attached', fn() => empty($mi[$b]));
    attempt('unset attached', function () use ($mi, $b) { unset($mi[$b]); return $mi->countIterators(); });
    attempt('unset string key', function () use ($mi) { unset($mi['k']); });
}
// the info is stored as given: no string|int|null screen
$mi = new MultipleIterator(MultipleIterator::MIT_NEED_ANY);
$it = new ArrayIterator(['x']);
$mi[$it] = [1, 2];
var_dump($mi->countIterators(), $mi->containsIterator($it));
$mi->setFlags(MultipleIterator::MIT_NEED_ANY | MultipleIterator::MIT_KEYS_ASSOC);
attempt('assoc key of an array info', fn() => $mi->key());
--EXPECT--
== flags 0
write iterator: 2
write stdClass: TypeError: Can only attach objects that implement the Iterator interface
write aggregate: TypeError: Can only attach objects that implement the Iterator interface
write string key: Error: Cannot use object of type MultipleIterator as array
append: Error: Cannot use object of type MultipleIterator as array
read attached: "b"
read missing: UnexpectedValueException: Object not found
read string key: Error: Cannot use object of type MultipleIterator as array
isset attached: true
isset missing: false
empty attached: false
unset attached: 1
unset string key: Error: Cannot use object of type MultipleIterator as array
== flags 1
write iterator: 2
write stdClass: TypeError: Can only attach objects that implement the Iterator interface
write aggregate: TypeError: Can only attach objects that implement the Iterator interface
write string key: Error: Cannot use object of type MultipleIterator as array
append: Error: Cannot use object of type MultipleIterator as array
read attached: Error: Cannot use object of type MultipleIterator as array
read missing: Error: Cannot use object of type MultipleIterator as array
read string key: Error: Cannot use object of type MultipleIterator as array
isset attached: Error: Cannot use object of type MultipleIterator as array
isset missing: Error: Cannot use object of type MultipleIterator as array
empty attached: Error: Cannot use object of type MultipleIterator as array
unset attached: 1
unset string key: Error: Cannot use object of type MultipleIterator as array
== flags 2
write iterator: Error: Cannot use object of type MultipleIterator as array
write stdClass: Error: Cannot use object of type MultipleIterator as array
write aggregate: Error: Cannot use object of type MultipleIterator as array
write string key: Error: Cannot use object of type MultipleIterator as array
append: Error: Cannot use object of type MultipleIterator as array
read attached: "b"
read missing: UnexpectedValueException: Object not found
read string key: Error: Cannot use object of type MultipleIterator as array
isset attached: true
isset missing: false
empty attached: false
unset attached: 0
unset string key: Error: Cannot use object of type MultipleIterator as array
== flags 4
write iterator: 2
write stdClass: TypeError: Can only attach objects that implement the Iterator interface
write aggregate: TypeError: Can only attach objects that implement the Iterator interface
write string key: Error: Cannot use object of type MultipleIterator as array
append: Error: Cannot use object of type MultipleIterator as array
read attached: "b"
read missing: UnexpectedValueException: Object not found
read string key: Error: Cannot use object of type MultipleIterator as array
isset attached: true
isset missing: false
empty attached: false
unset attached: Error: Cannot use object of type MultipleIterator as array
unset string key: Error: Cannot use object of type MultipleIterator as array
int(1)
bool(true)
assoc key of an array info: InvalidArgumentException: Sub-Iterator is associated with NULL
