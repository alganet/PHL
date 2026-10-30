--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trace string names an anonymous class by its short name
--FILE--
<?php
function frames(string $trace): string {
    // keep only the "Class->method()" part of each line
    return implode("\n", array_map(fn($l) => preg_replace('/^#\d+ .*?: /', '', $l), explode("\n", $trace)));
}
$o = new class {
    function f() { return (new Exception)->getTraceAsString(); }
    static function s() { ob_start(); debug_print_backtrace(); return ob_get_clean(); }
};
echo frames($o->f()), "\n";
echo frames(rtrim($o::s())), "\n";
$p = new class extends ArrayObject {
    function g() { throw new LogicException('x'); }
};
try {
    $p->g();
} catch (LogicException $e) {
    echo frames($e->getTraceAsString()), "\n";
    var_dump(strlen($e->getTrace()[0]['class']) > strlen('ArrayObject@anonymous'));
}
?>
--EXPECT--
class@anonymous->f()
#1 {main}
class@anonymous::s()
ArrayObject@anonymous->g()
#1 {main}
bool(true)
