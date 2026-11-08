--TEST--
A native accessor a C dimension handler stands for leaves no frame in a trace; SplDoublyLinkedList's and user ones do
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
zend.exception_ignore_args=1
--FILE--
<?php
class U implements ArrayAccess {
    function offsetExists($o): bool { throw new LogicException("exists"); }
    function offsetGet($o): mixed { throw new LogicException("get"); }
    function offsetSet($o, $v): void { throw new LogicException("set"); }
    function offsetUnset($o): void { throw new LogicException("unset"); }
}
function trace(string $what, callable $f) {
    try { $f(); echo "$what: no throw\n"; }
    catch (Throwable $e) {
        echo "$what: ", get_class($e), ": ", $e->getMessage(), " @", $e->getLine(), "\n", $e->getTraceAsString(), "\n";
    }
}
$fa = new SplFixedArray(1);
$dl = new SplDoublyLinkedList();
$os = new SplObjectStorage();
$wm = new WeakMap();
$u = new U;
$ao = new ArrayObject([]);
class H extends SplObjectStorage { function getHash(object $o): string { return spl_object_hash($o); } }
$h = new H;
trace('fa read', function () use ($fa) { return $fa[3]; });
trace('fa write', function () use ($fa) { $fa[3] = 1; });
trace('fa unset', function () use ($fa) { unset($fa[3]); });
trace('fa bad key', function () use ($fa) { return $fa['x']; });
trace('dl read', function () use ($dl) { return $dl[0]; });
trace('dl write', function () use ($dl) { $dl[4] = 1; });
trace('dl unset', function () use ($dl) { unset($dl[0]); });
trace('os read', function () use ($os) { return $os[new stdClass]; });
trace('wm read', function () use ($wm) { return $wm[new stdClass]; });
trace('wm key', function () use ($wm) { return $wm[1]; });
trace('u read', function () use ($u) { return $u[1]; });
trace('u isset', function () use ($u) { return isset($u[1]); });
trace('u write', function () use ($u) { $u[1] = 2; });
trace('u unset', function () use ($u) { unset($u[1]); });
trace('ao bad key', function () use ($ao) { return $ao[[]]; });
trace('ao write bad key', function () use ($ao) { $ao[[]] = 1; });
trace('hashed os read', function () use ($h) { return $h[new stdClass]; });
--EXPECTF--
fa read: OutOfBoundsException: Index invalid or out of range @22
#0 %s(9): {closure:%s:22}()
#1 %s(22): trace()
#2 {main}
fa write: OutOfBoundsException: Index invalid or out of range @23
#0 %s(9): {closure:%s:23}()
#1 %s(23): trace()
#2 {main}
fa unset: OutOfBoundsException: Index invalid or out of range @24
#0 %s(9): {closure:%s:24}()
#1 %s(24): trace()
#2 {main}
fa bad key: TypeError: Cannot access offset of type string on SplFixedArray @25
#0 %s(9): {closure:%s:25}()
#1 %s(25): trace()
#2 {main}
dl read: OutOfRangeException: SplDoublyLinkedList::offsetGet(): Argument #1 ($index) is out of range @26
#0 %s(26): SplDoublyLinkedList->offsetGet()
#1 %s(9): {closure:%s:26}()
#2 %s(26): trace()
#3 {main}
dl write: OutOfRangeException: SplDoublyLinkedList::offsetSet(): Argument #1 ($index) is out of range @27
#0 %s(27): SplDoublyLinkedList->offsetSet()
#1 %s(9): {closure:%s:27}()
#2 %s(27): trace()
#3 {main}
dl unset: OutOfRangeException: SplDoublyLinkedList::offsetUnset(): Argument #1 ($index) is out of range @28
#0 %s(28): SplDoublyLinkedList->offsetUnset()
#1 %s(9): {closure:%s:28}()
#2 %s(28): trace()
#3 {main}
os read: UnexpectedValueException: Object not found @29
#0 %s(9): {closure:%s:29}()
#1 %s(29): trace()
#2 {main}
wm read: Error: Object stdClass#9 not contained in WeakMap @30
#0 %s(9): {closure:%s:30}()
#1 %s(30): trace()
#2 {main}
wm key: TypeError: WeakMap key must be an object @31
#0 %s(9): {closure:%s:31}()
#1 %s(31): trace()
#2 {main}
u read: LogicException: get @4
#0 %s(32): U->offsetGet()
#1 %s(9): {closure:%s:32}()
#2 %s(32): trace()
#3 {main}
u isset: LogicException: exists @3
#0 %s(33): U->offsetExists()
#1 %s(9): {closure:%s:33}()
#2 %s(33): trace()
#3 {main}
u write: LogicException: set @5
#0 %s(34): U->offsetSet()
#1 %s(9): {closure:%s:34}()
#2 %s(34): trace()
#3 {main}
u unset: LogicException: unset @6
#0 %s(35): U->offsetUnset()
#1 %s(9): {closure:%s:35}()
#2 %s(35): trace()
#3 {main}
ao bad key: TypeError: Cannot access offset of type array on ArrayObject @36
#0 %s(9): {closure:%s:36}()
#1 %s(36): trace()
#2 {main}
ao write bad key: TypeError: Cannot access offset of type array on ArrayObject @37
#0 %s(9): {closure:%s:37}()
#1 %s(37): trace()
#2 {main}
hashed os read: UnexpectedValueException: Object not found @38
#0 %s(38): SplObjectStorage->offsetGet()
#1 %s(9): {closure:%s:38}()
#2 %s(38): trace()
#3 {main}
