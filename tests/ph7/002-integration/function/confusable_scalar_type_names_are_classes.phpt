--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
integer, double and resource in a type are class names, with php's warning
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
namespace {
    function asInteger(integer $x) { return 'ran'; }
    function asDouble(): double { return 1.5; }
    class Integer {}
    function capitalised(Integer $x) { return get_class($x); }
    function fullyQualified(\boolean $x) { return 'ran'; }

    try { asInteger(1); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
    try { asDouble(); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
    echo capitalised(new Integer), "\n";
}
namespace Lib {
    function local(resource $r) {}
}
?>
--EXPECTF--

Warning: "integer" will be interpreted as a class name. Did you mean "int"? Write "\integer" to suppress this warning in %s on line 3

Warning: "double" will be interpreted as a class name. Did you mean "float"? Write "\double" to suppress this warning in %s on line 4

Warning: "resource" is not a supported builtin type and will be interpreted as a class name. Write "\Lib\resource" or import the class with "use" to suppress this warning in %s on line 14
asInteger(): Argument #1 ($x) must be of type integer, int given, called in %s on line 9
asDouble(): Return value must be of type double, float returned
Integer
