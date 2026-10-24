--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Enum cases and XML parsers are equal only to themselves, and no relational operator orders them
--FILE--
<?php
enum CmpEnumE { case A; case B; } enum CmpEnumF: int { case X = 1; case Y = 2; }
$cmpe_pairs = [[CmpEnumE::A, CmpEnumE::B], [CmpEnumE::B, CmpEnumE::A], [CmpEnumE::A, CmpEnumE::A], [CmpEnumF::X, CmpEnumF::Y], [CmpEnumF::Y, CmpEnumF::X], [CmpEnumE::A, CmpEnumF::X], [CmpEnumE::A, 1], [1, CmpEnumE::A], [CmpEnumE::A, null], [CmpEnumE::A, 'A'], [CmpEnumE::A, true], [CmpEnumE::A, new stdClass], [new stdClass, CmpEnumE::A], [CmpEnumE::A, [1]]];
foreach ($cmpe_pairs as [$cmpe_a, $cmpe_b]) {
  $cmpe_n = fn($v) => is_object($v) ? ($v instanceof UnitEnum ? get_class($v) . '::' . $v->name : 'obj') : json_encode($v);
  $cmpe_r = [];
  foreach (['<' => fn() => $cmpe_a < $cmpe_b, '>' => fn() => $cmpe_a > $cmpe_b, '<=' => fn() => $cmpe_a <= $cmpe_b, '>=' => fn() => $cmpe_a >= $cmpe_b, '==' => fn() => $cmpe_a == $cmpe_b, '<=>' => fn() => $cmpe_a <=> $cmpe_b] as $cmpe_op => $cmpe_f) {
    try { $cmpe_r[] = "$cmpe_op:" . var_export($cmpe_f(), true); } catch (Throwable $e) { $cmpe_r[] = "$cmpe_op:" . get_class($e); }
  }
  echo $cmpe_n($cmpe_a), ' vs ', $cmpe_n($cmpe_b), ' ', implode(' ', $cmpe_r), "\n";
}
$cmpe_arr = [CmpEnumE::B, CmpEnumE::A]; sort($cmpe_arr); echo json_encode(array_map(fn($c) => $c->name, $cmpe_arr)), "\n";
echo max(CmpEnumE::A, CmpEnumE::B)->name, min(CmpEnumE::A, CmpEnumE::B)->name, "\n";
echo in_array(CmpEnumE::A, [CmpEnumE::B]) ? 'Y' : 'N', array_search(CmpEnumE::B, [CmpEnumE::A, CmpEnumE::B]), "\n";
$cmpe_p = xml_parser_create();
$cmpe_q = xml_parser_create();
var_dump($cmpe_p == $cmpe_q, $cmpe_p < $cmpe_q, $cmpe_p <=> $cmpe_q, $cmpe_p == $cmpe_p, $cmpe_p > null);
--EXPECT--
CmpEnumE::A vs CmpEnumE::B <:false >:false <=:false >=:false ==:false <=>:1
CmpEnumE::B vs CmpEnumE::A <:false >:false <=:false >=:false ==:false <=>:1
CmpEnumE::A vs CmpEnumE::A <:false >:false <=:true >=:true ==:true <=>:0
CmpEnumF::X vs CmpEnumF::Y <:false >:false <=:false >=:false ==:false <=>:1
CmpEnumF::Y vs CmpEnumF::X <:false >:false <=:false >=:false ==:false <=>:1
CmpEnumE::A vs CmpEnumF::X <:false >:false <=:false >=:false ==:false <=>:1
CmpEnumE::A vs 1 <:false >:false <=:false >=:false ==:false <=>:1
1 vs CmpEnumE::A <:false >:false <=:false >=:false ==:false <=>:1
CmpEnumE::A vs null <:false >:true <=:false >=:true ==:false <=>:1
CmpEnumE::A vs "A" <:false >:false <=:false >=:false ==:false <=>:1
CmpEnumE::A vs true <:false >:false <=:true >=:true ==:true <=>:0
CmpEnumE::A vs obj <:false >:false <=:false >=:false ==:false <=>:1
obj vs CmpEnumE::A <:false >:false <=:false >=:false ==:false <=>:1
CmpEnumE::A vs [1] <:false >:false <=:false >=:false ==:false <=>:1
["A","B"]
AB
N1
bool(false)
bool(false)
int(1)
bool(true)
bool(true)
