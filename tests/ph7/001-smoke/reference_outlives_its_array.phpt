--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
a reference to an element that outlives its array is freed with the referencing variable
--FILE--
<?php
function frs_elem() { $a = [1, 2]; $r = &$a[0]; unset($a); }
function frs_two() { $a = [1, 2]; $r = &$a[0]; $s = &$a[1]; unset($a); }
function frs_nested() { $a = [[1], [2]]; $r = &$a[0]; unset($a); }
function frs_foreach() { $a = [1, 2]; foreach ($a as &$v) { } unset($a); }
foreach (['frs_elem', 'frs_two', 'frs_nested', 'frs_foreach'] as $frs_f) {
    for ($i = 0; $i < 100; $i++) $frs_f();
    /* a leak grows every window; the allocator taking one more 32 KB slab
     * (where it falls depends on everything run before) grows one */
    $frs_grew = 0;
    for ($frs_w = 0; $frs_w < 3; $frs_w++) {
        $frs_m = memory_get_usage();
        for ($i = 0; $i < 2000; $i++) $frs_f();
        $frs_grew += memory_get_usage() - $frs_m >= 4096 ? 1 : 0;
    }
    echo $frs_f, ' ', $frs_grew === 3 ? 'grew' : 'flat', "\n";
}
function frs_value() { $a = [1]; $r = &$a[0]; unset($a); return $r; }
echo frs_value(), "\n";
function &frs_byref() { $a = [1, 2]; $r = &$a[0]; unset($a); return $r; }
$frs_q = &frs_byref(); echo $frs_q, "\n"; $frs_q = 3; echo $frs_q, "\n";
function frs_param(&$p) { $r = &$p; $r = [7]; }
$frs_z = 1; frs_param($frs_z); echo json_encode($frs_z), "\n";
function frs_dtor() {
    $a = [new class { function __destruct() { echo "D "; } }];
    $r = &$a[0];
    unset($a);
    echo "after-unset ";
}
frs_dtor(); echo "\n";
function frs_gen() { $a = [1, 2]; $r = &$a[1]; unset($a); yield $r; yield $r; }
foreach (frs_gen() as $frs_v) echo $frs_v; echo "\n";
--EXPECT--
frs_elem flat
frs_two flat
frs_nested flat
frs_foreach flat
1
1
3
[7]
after-unset D 
22
