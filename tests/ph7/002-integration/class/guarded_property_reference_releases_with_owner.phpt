--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property no reference can reach is released with its object after a bind is tried
--FILE--
<?php
class Item { function __construct(public string $n) {} function __destruct() { echo "free {$this->n}\n"; } }
class Box {
    public readonly Item $obj;
    public readonly array $list;
    public private(set) array $guarded;
    function __construct(string $n) {
        $this->obj = new Item("$n obj");
        $this->list = [new Item("$n list")];
        $this->guarded = [new Item("$n guarded")];
    }
}
function bind(): void {
    $box = new Box("a");
    $copy = &$box->obj;
    echo "bound\n";
}
bind();
echo "after call\n";
$box = new Box("b");
try { $r = &$box->list; } catch (Error $e) { echo $e->getMessage(), "\n"; }
try { $r = &$box->guarded; } catch (Error $e) { echo $e->getMessage(), "\n"; }
$box = null;
echo "after release\n";
--EXPECT--
bound
free a list
free a guarded
free a obj
after call
Cannot indirectly modify readonly property Box::$list
Cannot indirectly modify private(set) property Box::$guarded from global scope
free b obj
free b list
free b guarded
after release
