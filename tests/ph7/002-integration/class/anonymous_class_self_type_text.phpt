--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A typed-property message on an anonymous class keeps self as written
--FILE--
<?php
$a = new class {
    public self $v; public ?self $w; public self|int $u;
    function m(self $x) {} function r(): self { return new stdClass; } function s(): static { return new stdClass; }
};
foreach ([fn() => $a->v = 0, fn() => $a->w = 'x', fn() => $a->u = 'x', fn() => $a->m(1), fn() => $a->r(), fn() => $a->s()] as $f) {
    try { $f(); } catch (Error $e) { echo str_replace(__FILE__, 'F', preg_replace('/class@anonymous\S*/', 'class@anonymous', $e->getMessage())), "\n"; }
}

--EXPECT--
Cannot assign int to property class@anonymous of type self
Cannot assign string to property class@anonymous of type ?self
Cannot assign string to property class@anonymous of type self|int
class@anonymous Argument #1 ($x) must be of type class@anonymous int given, called in F on line 6
class@anonymous Return value must be of type class@anonymous stdClass returned
class@anonymous Return value must be of type class@anonymous stdClass returned
