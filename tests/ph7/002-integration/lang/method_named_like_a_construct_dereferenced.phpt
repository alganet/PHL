--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A method named empty, eval, isset or exit is dereferenced like any other
--FILE--
<?php
class S {
    public $x = 3;
    static function empty($a = 0) { return new S; }
    function eval() { return $this; }
    function isset() { return $this; }
    function exit() { return $this; }
}
$o = new S;
echo S::empty(1)->eval()->x, $o->isset()->x, $o->exit()->x, $o?->empty()->x, "\n";
--EXPECT--
3333
