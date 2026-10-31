--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class initializer that throws traces a [constant expression] frame
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
class Arr { public static $s = ['k' => UNDEF_A]; }
class Lone { public static $s = UNDEF_B; }
class Inst { public $p = [UNDEF_C]; }
enum Back: int { case A = UNDEF_D; }
class Outer { const A = [Inner::X]; }
class Inner { const X = [UNDEF_E]; }
function reach() { return Arr::$s; }

$probes = [
    'static array' => fn() => Arr::$s,
    'lone constant' => fn() => Lone::$s,
    'instance default' => fn() => new Inst,
    'enum case' => fn() => Back::A,
    'nested constant' => fn() => Outer::A,
    'from a function' => fn() => reach(),
];
foreach ($probes as $what => $probe) {
    try {
        $probe();
    } catch (Error $e) {
        $frames = array_map(fn($f) => preg_replace('/\{closure:[^}]*\}/', '{closure}', $f['function']) . (isset($f['line']) ? '@' . $f['line'] : '') . '[' . implode(',', array_keys($f)) . ']', $e->getTrace());
        echo $what, ': ', implode(' < ', array_slice($frames, 0, 2)), "\n";
    }
}
?>
--EXPECT--
static array: [constant expression]@11[file,line,function] < {closure}@20[file,line,function,args]
lone constant: {closure}@20[file,line,function,args]
instance default: [constant expression]@13[file,line,function] < {closure}@20[file,line,function,args]
enum case: [constant expression]@14[file,line,function] < {closure}@20[file,line,function,args]
nested constant: [constant expression]@15[file,line,function] < {closure}@20[file,line,function,args]
from a function: [constant expression]@8[file,line,function] < reach@16[file,line,function,args]
