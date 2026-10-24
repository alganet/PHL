--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reference to or from a hooked property is php's Error, except inside its own hooks
--FILE--
<?php
class HookRefU { public string $name = 'x' { get => $this->name; set { $this->name = $value; } } public array $arr = [1] { set { $this->arr = $value; } } public int $g = 1 { get => $this->g; } public $plain = 1; }
function hr_by(&$r) { $r = 'by'; }
$hr_cases = [
 '=& get+set' => function ($u) { $r = &$u->name; $r = 'w'; },
 '=& set only' => function ($u) { $r = &$u->arr; },
 '=& get only' => function ($u) { $r = &$u->g; },
 'byref arg' => function ($u) { hr_by($u->name); },
 'array elem ref' => function ($u) { $a = [&$u->name]; },
 'foreach ref' => function ($u) { foreach ($u->arr as &$hr_v) {} },
 'dim write' => function ($u) { $u->arr[] = 2; },
 'list plain' => function ($u) { [$u->name] = ['L']; },
 'byref list' => function ($u) { $src = ['z']; [&$u->name] = $src; },
 'plain ref' => function ($u) { $r = &$u->plain; $r = 9; },
 'compound' => function ($u) { $u->name .= '!'; },
 'incr' => function ($u) { $u->g++; },
];
foreach ($hr_cases as $hr_n => $hr_f) { $hr_u = new HookRefU; try { $hr_f($hr_u); echo "$hr_n: ok ", json_encode([$hr_u->name, $hr_u->arr, $hr_u->plain]), "\n"; } catch (Error $e) { echo "$hr_n: ", get_class($e), ": ", $e->getMessage(), "\n"; } }
class HookRefV { public string $p = 'a' { set { $r = &$this->p; $r = $value . '!'; } } }
$hr_v = new HookRefV; $hr_v->p = 'b'; echo $hr_v->p, "\n";
$hr_x = 'X'; $hr_u = new HookRefU; try { $hr_u->name = &$hr_x; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
class HookRefW { public $q { get => 'virt'; } } $hr_w = new HookRefW; try { $r = &$hr_w->q; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
--EXPECT--
=& get+set: Error: Indirect modification of HookRefU::$name is not allowed
=& set only: Error: Indirect modification of HookRefU::$arr is not allowed
=& get only: Error: Indirect modification of HookRefU::$g is not allowed
byref arg: Error: Indirect modification of HookRefU::$name is not allowed
array elem ref: Error: Indirect modification of HookRefU::$name is not allowed
foreach ref: Error: Indirect modification of HookRefU::$arr is not allowed
dim write: Error: Indirect modification of HookRefU::$arr is not allowed
list plain: ok ["L",[1],1]
byref list: Error: Cannot assign by reference to overloaded object
plain ref: ok ["x",[1],9]
compound: ok ["x!",[1],1]
incr: ok ["x",[1],1]
b!
Error: Cannot assign by reference to overloaded object
Error: Indirect modification of HookRefW::$q is not allowed
