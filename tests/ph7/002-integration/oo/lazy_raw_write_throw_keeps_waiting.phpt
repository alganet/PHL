--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A raw lazy write that throws leaves the property waiting
--FILE--
<?php
class One { public int $a; }
class Two { public int $a; public $b; }
foreach ([One::class, Two::class] as $cls) {
    foreach (['ghost', 'proxy'] as $kind) {
        echo "# $cls $kind\n";
        $r = new ReflectionClass($cls);
        $o = $kind === 'ghost'
            ? $r->newLazyGhost(function ($o) { echo "init\n"; })
            : $r->newLazyProxy(function () use ($cls) { echo "init\n"; return new $cls; });
        $p = $r->getProperty('a');
        try {
            $p->setRawValueWithoutLazyInitialization($o, new stdClass);
        } catch (TypeError $e) {
            echo $e->getMessage(), "\n";
        }
        var_dump($p->isLazy($o), $r->isUninitializedLazyObject($o));
        $p->setRawValueWithoutLazyInitialization($o, 3);
        var_dump($p->isLazy($o), $r->isUninitializedLazyObject($o));
        var_dump($o->a);
    }
}
echo "# skipped first\n";
$r = new ReflectionClass(Two::class);
$o = $r->newLazyGhost(function ($o) { echo "init\n"; });
$p = $r->getProperty('a');
$p->skipLazyInitialization($o);
try {
    $p->setRawValueWithoutLazyInitialization($o, new stdClass);
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
var_dump($p->isLazy($o));
$o->a = 5;
var_dump($r->isUninitializedLazyObject($o));
echo "# written first\n";
class Ro { public readonly int $a; public $b; }
$r = new ReflectionClass(Ro::class);
$o = $r->newLazyGhost(function ($o) { echo "init\n"; });
$p = $r->getProperty('a');
$p->setRawValueWithoutLazyInitialization($o, 1);
try {
    $p->setRawValueWithoutLazyInitialization($o, 2);
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
var_dump($p->isLazy($o), $o->a);
--EXPECT--
# One ghost
Cannot assign stdClass to property One::$a of type int
bool(true)
bool(true)
bool(false)
bool(false)
int(3)
# One proxy
Cannot assign stdClass to property One::$a of type int
bool(true)
bool(true)
bool(false)
bool(false)
int(3)
# Two ghost
Cannot assign stdClass to property Two::$a of type int
bool(true)
bool(true)
bool(false)
bool(true)
int(3)
# Two proxy
Cannot assign stdClass to property Two::$a of type int
bool(true)
bool(true)
bool(false)
bool(true)
int(3)
# skipped first
Cannot assign stdClass to property Two::$a of type int
bool(false)
bool(true)
# written first
Cannot modify readonly property Ro::$a
bool(false)
int(1)
