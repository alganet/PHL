--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference return of a property fetch is no "Only variable references" case
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Overloaded {
    public function __get($name) { return "got $name"; }
}
function byValue() { return 'value'; }

function &overloadedProperty() { $o = new Overloaded; return $o->missing; }
function &plainProperty() { $o = new stdClass; return $o->made; }
function &element() { $a = []; return $a['made']; }
function &callAnswer() { return byValue(); }
function &literal() { return 'literal'; }

foreach (['overloadedProperty', 'plainProperty', 'element', 'callAnswer', 'literal'] as $f) {
    echo "-- $f\n";
    $r = &$f();
    var_dump($r);
}
?>
--EXPECTF--
-- overloadedProperty

Notice: Indirect modification of overloaded property Overloaded::$missing has no effect in %s on line 7
string(11) "got missing"
-- plainProperty
NULL
-- element
NULL
-- callAnswer

Notice: Only variable references should be returned by reference in %s on line 10
string(5) "value"
-- literal

Notice: Only variable references should be returned by reference in %s on line 11
string(7) "literal"
