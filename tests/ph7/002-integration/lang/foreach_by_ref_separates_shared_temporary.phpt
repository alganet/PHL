--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference foreach over a temporary walks a copy of an array it shares
--FILE--
<?php
const LIST_A = ['a', 'b'];

class Box {
    const LIST_B = ['a', 'b'];
    public array $items = ['a', 'b'];
    public static array $shared = ['a', 'b'];
    public function items() { return $this->items; }
    public function &itemsRef() { return $this->items; }
    public static function shared() { return static::$shared; }
}

function same(array $x) { return $x; }
function &alias(array &$x) { return $x; }

$local = ['a', 'b'];
foreach (same($local) as &$v) { $v .= '!'; }
unset($v);
foreach (LIST_A as &$v) { $v .= '!'; }
unset($v);
foreach (Box::LIST_B as &$v) { $v .= '!'; }
unset($v);
$box = new Box;
foreach ($box->items() as &$v) { $v .= '!'; }
unset($v);
foreach (Box::shared() as &$v) { $v .= '!'; }
unset($v);
echo implode(',', $local), ' | ', implode(',', LIST_A), ' | ', implode(',', Box::LIST_B), ' | ',
    implode(',', $box->items), ' | ', implode(',', Box::$shared), "\n";

// a reference answer is the variable itself, and is written
foreach (alias($local) as &$v) { $v .= '?'; }
unset($v);
foreach ($box->itemsRef() as &$v) { $v .= '?'; }
unset($v);
echo implode(',', $local), ' | ', implode(',', $box->items), "\n";
?>
--EXPECT--
a,b | a,b | a,b | a,b | a,b
a?,b? | a?,b?
