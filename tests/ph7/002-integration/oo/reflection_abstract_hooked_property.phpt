--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Reflection reports a property with a bodyless hook as abstract, and a virtual one without a default
--DESCRIPTION--
A property is abstract when it is declared so or has a hook with no body --
every hooked property an interface states. php's IS_ABSTRACT bit (64) is in
its modifiers, isAbstract() says so and its export starts with `abstract`. A
VIRTUAL property has no slot, so even untyped it has no default: no `= NULL`
in the export, hasDefaultValue() false, and getDefaultValue() is the
deprecated question.
--INI--
error_reporting=-1
display_errors=1
log_errors=0
--FILE--
<?php
interface RahI { public $p { get; } }
interface RahJ extends RahI { public $p { get; set; } public int $t { set; } }
abstract class RahA { abstract public $a { get; } public $b { get => 1; } public $c = 2 { get => $this->c; } }
foreach ([['RahI', 'p'], ['RahJ', 'p'], ['RahJ', 't'], ['RahA', 'a'], ['RahA', 'b'], ['RahA', 'c']] as [$c, $n]) {
    $r = new ReflectionProperty($c, $n);
    echo $r;
    var_dump($r->isAbstract(), $r->getModifiers(), $r->hasDefaultValue());
}
var_dump((new ReflectionProperty('RahA', 'b'))->getDefaultValue());
?>
--EXPECTF--
Property [ abstract public virtual $p { get; } ]
bool(true)
int(577)
bool(false)
Property [ abstract public virtual $p { get; set; } ]
bool(true)
int(577)
bool(false)
Property [ abstract public virtual int $t { set; } ]
bool(true)
int(577)
bool(false)
Property [ abstract public virtual $a { get; } ]
bool(true)
int(577)
bool(false)
Property [ public virtual $b { get; } ]
bool(false)
int(513)
bool(false)
Property [ public $c = 2 { get; } ]
bool(false)
int(1)
bool(true)

Deprecated: ReflectionProperty::getDefaultValue() for a property without a default value is deprecated, use ReflectionProperty::hasDefaultValue() to check if the default value exists in %s on line 10
NULL
