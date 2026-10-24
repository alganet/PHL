--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference foreach over an ArrayObject, ArrayIterator or WeakMap writes through to the container
--FILE--
<?php
$fbw_ao = new ArrayObject(['a' => 1, 'b' => 2, 3 => 3]);
foreach ($fbw_ao as $fbw_k => &$fbw_v) { $fbw_v = "$fbw_k:$fbw_v"; } echo json_encode($fbw_ao->getArrayCopy()), "\n";
$fbw_v = 'last'; echo json_encode($fbw_ao->getArrayCopy()), "\n"; unset($fbw_v);
$fbw_ai = new ArrayIterator([1, 2, 3]);
foreach ($fbw_ai as $fbw_k => &$fbw_v) { if ($fbw_k == 0) unset($fbw_ai[1]); $fbw_v *= 10; } unset($fbw_v); echo json_encode($fbw_ai->getArrayCopy()), "\n";
$fbw_ai = new ArrayIterator([1, 2]);
foreach ($fbw_ai as $fbw_k => &$fbw_v) { if ($fbw_k == 0) $fbw_ai[] = 9; $fbw_v += 100; } unset($fbw_v); echo json_encode($fbw_ai->getArrayCopy()), "\n";
$fbw_ao = new ArrayObject([1, 2]);
foreach ($fbw_ao as &$fbw_x) { foreach ($fbw_ao as &$fbw_y) { $fbw_y++; } unset($fbw_y); $fbw_x += 10; } unset($fbw_x); echo json_encode($fbw_ao->getArrayCopy()), "\n";
class FbwSub extends ArrayObject {} $fbw_s = new FbwSub([5]); foreach ($fbw_s as &$fbw_v) $fbw_v = 6; unset($fbw_v); echo json_encode($fbw_s->getArrayCopy()), "\n";
$fbw_r = new RecursiveArrayIterator([[1], 2]); foreach ($fbw_r as &$fbw_v) { $fbw_v = is_array($fbw_v) ? 'arr' : $fbw_v * 2; } unset($fbw_v); echo json_encode($fbw_r->getArrayCopy()), "\n";
$fbw_m = new WeakMap; $fbw_k1 = new stdClass; $fbw_k2 = new stdClass; $fbw_m[$fbw_k1] = [1]; $fbw_m[$fbw_k2] = 2;
foreach ($fbw_m as $fbw_k => &$fbw_v) { if (is_array($fbw_v)) $fbw_v[] = 5; else $fbw_v++; } unset($fbw_v); echo json_encode([$fbw_m[$fbw_k1], $fbw_m[$fbw_k2]]), "\n";
$fbw_ao = new ArrayObject([1, 2]); foreach ($fbw_ao as $fbw_k => &$fbw_v) { $fbw_copy = $fbw_v; $fbw_v = [$fbw_copy]; } unset($fbw_v); echo json_encode($fbw_ao->getArrayCopy()), "\n";
--EXPECT--
{"a":"a:1","b":"b:2","3":"3:3"}
{"a":"a:1","b":"b:2","3":"last"}
{"0":10,"2":30}
[101,102,109]
[13,14]
[6]
["arr",4]
[[1,5],3]
[[1],[2]]
