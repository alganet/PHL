--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property hook keeps its own #[...] attributes, as the method php compiles it to
--DESCRIPTION--
php compiles a hook as a METHOD, so the attribute groups written ahead of it
are that method's: getHook()->getAttributes() lists them with their arguments,
newInstance() checks the METHOD target, and a #[\Deprecated] hook deprecates
its call, naming it `C::$z::get()`. An #[\Override] on a hook is satisfied by a
parent's hook of the same kind or by a parent property with no hooks.
--INI--
error_reporting=-1
display_errors=1
log_errors=0
--FILE--
<?php
#[Attribute(Attribute::TARGET_ALL)] class PhaA { function __construct(public $v = 0) {} }
#[Attribute(Attribute::TARGET_METHOD)] class PhaM {}
#[Attribute(Attribute::TARGET_PROPERTY)] class PhaP {}
class PhaBase { public $w = 1; public $u { get => 1; } }
class PhaC extends PhaBase {
    #[PhaP] public $x { #[PhaA(1)] #[PhaM] get => 1; #[PhaA(v: 2)] set { } }
    public $y { #[PhaP] get => 2; }
    public $z { #[\Deprecated] get => 3; #[\Deprecated('use w')] set { } }
    public $w { #[\Override] get => 4; #[\Override] set { } }
    public $u { #[\Override] get => 5; }
}
interface PhaI { public $q { #[PhaA(9)] get; } }
$r = new ReflectionProperty('PhaC', 'x');
foreach ($r->getHooks() as $k => $h) {
    echo $k, ':';
    foreach ($h->getAttributes() as $a) {
        echo ' ', $a->getName(), json_encode($a->getArguments());
    }
    echo "\n";
}
foreach ($r->getAttributes() as $a) {
    echo 'property: ', $a->getName(), "\n";
}
echo json_encode((new ReflectionProperty('PhaI', 'q'))->getHook(PropertyHookType::Get)->getAttributes()[0]->getArguments()), "\n";
foreach ((new ReflectionProperty('PhaC', 'y'))->getHook(PropertyHookType::Get)->getAttributes() as $a) {
    try {
        $a->newInstance();
    } catch (Throwable $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}
$c = new PhaC;
echo $c->z, "\n";
$c->z = 1;
echo $c->w, $c->u, "\n";
?>
--EXPECTF--
get: PhaA[1] PhaM[]
set: PhaA{"v":2}
property: PhaP
[9]
Error: Attribute "PhaP" cannot target method (allowed targets: property)

Deprecated: Method PhaC::$z::get() is deprecated in %s on line 34
3

Deprecated: Method PhaC::$z::set() is deprecated, use w in %s on line 35
45
