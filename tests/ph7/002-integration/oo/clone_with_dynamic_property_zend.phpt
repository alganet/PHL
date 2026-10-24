--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
POLICY DIVERGENCE the scope policy: clone() with an undeclared property deprecates and creates it (php half)
--DESCRIPTION--
The php half of clone_with_dynamic_property.phpt: the update creates a dynamic
property, with the 8.2 deprecation on a class that does not allow them and php's
Error on a readonly class. PHL refuses the deprecated creation (the scope policy).
--SKIPIF--
<?php
if (!function_exists('zend_version')) {
    echo "skip php half of the twin pair; PHL's behaviour is in the non-_zend member";
}
?>
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "[$no] $msg\n"; return true; });
class Plain { public $a = 1; }
#[AllowDynamicProperties]
class Allowed { public $a = 1; }
readonly class Frozen { public function __construct(public int $a = 1) {} }
$cases = ['stdClass' => new stdClass, 'Allowed' => new Allowed, 'Plain' => new Plain, 'Frozen' => new Frozen];
foreach ($cases as $name => $o) {
    try {
        $c = clone($o, ['extra' => 2]);
        echo "$name: ", json_encode(get_object_vars($c)), "\n";
    } catch (Error $e) {
        echo "$name: ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
// A plain store says the same, which is the rule clone() follows.
try {
    $p = new Plain;
    $p->extra = 2;
    echo json_encode(get_object_vars($p)), "\n";
} catch (Error $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
?>
--EXPECT--
stdClass: {"extra":2}
Allowed: {"a":1,"extra":2}
[8192] Creation of dynamic property Plain::$extra is deprecated
Plain: {"a":1,"extra":2}
Frozen: Error: Cannot create dynamic property Frozen::$extra
[8192] Creation of dynamic property Plain::$extra is deprecated
{"a":1,"extra":2}
