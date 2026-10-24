--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
POLICY DIVERGENCE the scope policy: clone() with an undeclared property creates no dynamic property (PHL half)
--DESCRIPTION--
php 8.5's clone($o, [...]) writes each update the way a plain store does, so
an undeclared name creates a dynamic property -- deprecated on a class without
#[AllowDynamicProperties], an Error on a readonly class. The scope policy refuses
the deprecated creation at every door, and clone() is one: the same Error a
plain store raises. stdClass and an #[AllowDynamicProperties] class still take
it. php's half is the _zend twin.
--SKIPIF--
<?php
if (function_exists('zend_version')) {
    echo "skip PHL half of the twin pair; php's behaviour is in the _zend twin";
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
Plain: Error: Cannot create dynamic property Plain::$extra
Frozen: Error: Cannot create dynamic property Frozen::$extra
Error: Cannot create dynamic property Plain::$extra
