--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Positional destructuring into a missing property hands each element to __set
--FILE--
<?php
set_error_handler(function ($n, $lsm_m) { echo "[$n] $lsm_m\n"; return true; });
class LsmM { public $d = []; public $real = 0; function __set($n, $lsm_v) { echo "set($n=", json_encode($lsm_v), ") "; if ($lsm_v === 'boom') throw new Exception("boom"); $this->d[$n] = $lsm_v; } }
$lsm_m = new LsmM;
try { [$lsm_m->a, $lsm_m->b, $lsm_m->c] = [1, 'boom', 3]; } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; } echo json_encode($lsm_m->d), "\n";
[$lsm_m->x, $lsm_m->real, $lsm_m->y] = [1, 2]; echo json_encode($lsm_m->d), $lsm_m->real, "\n";
[$lsm_m->n1, $lsm_m->n2] = null; echo json_encode($lsm_m->d), "\n";
[$lsm_m->o1, $lsm_m->o2] = new ArrayObject(['A', 'B']); echo json_encode($lsm_m->d), "\n";
$lsm_v = [5, 6]; [$lsm_m->r1, $lsm_m->r2] = $lsm_v; echo json_encode($lsm_m->d), "\n";
function lsm_f() { $lsm_m = new LsmM; [$lsm_m->z] = [7]; return $lsm_m->d; } echo json_encode(lsm_f()), "\n";
$lsm_arr = [[1, 2], [3, 4]]; foreach ($lsm_arr as [$lsm_m->fa, $lsm_m->fb]) {} echo json_encode($lsm_m->d), "\n";

restore_error_handler();
--EXPECT--
set(a=1) set(b="boom") caught boom
{"a":1}
set(x=1) [2] Undefined array key 2
set(y=null) {"a":1,"x":1,"y":null}2
set(n1=null) set(n2=null) {"a":1,"x":1,"y":null,"n1":null,"n2":null}
set(o1="A") set(o2="B") {"a":1,"x":1,"y":null,"n1":null,"n2":null,"o1":"A","o2":"B"}
set(r1=5) set(r2=6) {"a":1,"x":1,"y":null,"n1":null,"n2":null,"o1":"A","o2":"B","r1":5,"r2":6}
set(z=7) {"z":7}
set(fa=1) set(fb=2) set(fa=3) set(fb=4) {"a":1,"x":1,"y":null,"n1":null,"n2":null,"o1":"A","o2":"B","r1":5,"r2":6,"fa":3,"fb":4}
