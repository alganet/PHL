--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionProperty::__toString() of a dynamic property is its <dynamic> line, naming it whole
--FILE--
<?php
$obj = (object)["Foo" => true, "F\0oo" => 1];
echo new ReflectionProperty($obj, "Foo");
$r = new ReflectionProperty($obj, "F\0oo");
echo str_replace("\0", '\0', (string)$r);
var_dump(strlen((string)$r));
#[AllowDynamicProperties]
class P { public $declared = 1; }
$p = new P;
$p->dyn = 2;
echo new ReflectionProperty($p, 'dyn');
echo new ReflectionProperty($p, 'declared');
--EXPECT--
Property [ <dynamic> public $Foo ]
Property [ <dynamic> public $F\0oo ]
int(36)
Property [ <dynamic> public $dyn ]
Property [ public $declared = 1 ]
