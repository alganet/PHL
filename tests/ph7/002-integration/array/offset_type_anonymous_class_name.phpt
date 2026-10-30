--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An anonymous class used as an array offset is named by its display name
--FILE--
<?php
$o = new class {};
$p = new class extends ArrayObject {};
class Named {}
$cases = [
    function () use ($o) { $a = []; $a[$o] = 1; }, fn() => ([1])[$o], fn() => isset([1][$o]), fn() => array_key_exists($o, []),
    fn() => [$o => 1], fn() => ([1])[$p], fn() => ([1])[new Named],
    function () use ($o) { $a = [1]; unset($a[$o]); },
];
foreach ($cases as $f) { try { var_dump($f()); } catch (TypeError $e) { echo $e->getMessage(), "\n"; } }
--EXPECT--
Cannot access offset of type class@anonymous on array
Cannot access offset of type class@anonymous on array
Cannot access offset of type class@anonymous in isset or empty
Cannot access offset of type class@anonymous on array
Cannot access offset of type class@anonymous on array
Cannot access offset of type ArrayObject@anonymous on array
Cannot access offset of type Named on array
Cannot unset offset of type class@anonymous on array
