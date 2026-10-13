--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The class operand of :: is a plain read in isset(), empty(), ?? and assignment contexts
--FILE--
<?php
set_error_handler(function ($n, $s, $f, $l) { echo "E$n: $s @$l\n"; return true; });
class K { public static $p = 'kp'; public static $arr = ['k' => 1]; }
$cases = [
    'isset' => function () { return isset($a::$b); },
    'isset dim' => function () { return isset($a::$b[1]); },
    'empty' => function () { return empty($a::$b); },
    'coalesce' => function () { return $a::$b ?? 'd'; },
    'assign' => function () { $a::$b = 1; },
    'isset prop' => function () { return isset($o->c::$p); },
    'isset list' => function () { return isset($a::$b, $c); },
    'defined' => function () { $k = 'K'; return [isset($k::$p), $k::$p ?? 'x', empty($k::$arr['k'])]; },
];
foreach ($cases as $name => $f) {
    try {
        $r = $f();
        echo $name, ': ', json_encode($r), "\n";
    } catch (Error $e) {
        echo $name, ': ', get_class($e), ': ', $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
E2: Undefined variable $a @5
isset: Error: Class name must be a valid object or a string
E2: Undefined variable $a @6
isset dim: Error: Class name must be a valid object or a string
E2: Undefined variable $a @7
empty: Error: Class name must be a valid object or a string
E2: Undefined variable $a @8
coalesce: Error: Class name must be a valid object or a string
E2: Undefined variable $a @9
assign: Error: Class name must be a valid object or a string
E2: Undefined variable $o @10
E2: Attempt to read property "c" on null @10
isset prop: Error: Class name must be a valid object or a string
E2: Undefined variable $a @11
isset list: Error: Class name must be a valid object or a string
defined: [true,"kp",false]
