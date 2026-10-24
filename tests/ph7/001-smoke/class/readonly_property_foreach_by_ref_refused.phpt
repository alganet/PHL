--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference foreach over an object refuses at its first initialized readonly property
--FILE--
<?php
class RoForeachBase { public function __construct(public readonly int $base = 1) {} }
class RoForeachChild extends RoForeachBase { public $before = 'b'; public readonly int $late; public $after = 'a'; }
$rof_o = new RoForeachChild;
try {
    foreach ($rof_o as $rof_k => &$rof_v) echo "$rof_k ";
} catch (Error $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
unset($rof_v);
foreach ($rof_o as $rof_k => $rof_v) echo "$rof_k=", json_encode($rof_v), " ";
echo "\n";
class RoForeachLate { public $p = 1; public readonly int $late; public function fill() { $this->late = 2; } }
$rof_l = new RoForeachLate;
foreach ($rof_l as $rof_k => &$rof_v) { echo "$rof_k "; $rof_v = 5; }
unset($rof_v);
echo json_encode(get_object_vars($rof_l)), "\n";
$rof_l->fill();
try {
    foreach ($rof_l as $rof_k => &$rof_v) echo "$rof_k ";
} catch (Error $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
unset($rof_v);
--EXPECT--
Error: Cannot acquire reference to readonly property RoForeachBase::$base
base=1 before="b" after="a" 
p {"p":5}
p Error: Cannot acquire reference to readonly property RoForeachLate::$late
