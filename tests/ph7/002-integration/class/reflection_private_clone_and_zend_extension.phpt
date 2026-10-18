--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The Reflection classes declare a private __clone; ReflectionZendExtension has its full method set
--FILE--
<?php
// php declares a private __clone on the Reflection classes, in its own place in
// each method list; ReflectionZendExtension also carries getVersion/getAuthor/
// getURL/getCopyright, which answer the uninitialized-object Error here since
// no Zend extension can be reflected.
foreach (['ReflectionType', 'ReflectionNamedType', 'ReflectionExtension', 'ReflectionZendExtension', 'ReflectionReference'] as $c) {
    echo $c, ': ', implode(' ', array_map(fn($m) => $m->name . '/' . implode(',', Reflection::getModifierNames($m->getModifiers())),
        (new ReflectionClass($c))->getMethods())), "\n";
    $m = (new ReflectionClass($c))->getMethod('__clone');
    echo '  __clone declared by ', $m->getDeclaringClass()->name, "\n";
}
echo new ReflectionMethod('ReflectionZendExtension', 'getURL');
$o = new class('x') extends ReflectionZendExtension { function __construct($n) {} };
foreach (['getName', 'getVersion', 'getAuthor', 'getURL', 'getCopyright', '__toString'] as $m) {
    try { var_dump($o->$m()); } catch (Throwable $e) { echo $m, ': ', get_class($e), ': ', $e->getMessage(), "\n"; }
}
--EXPECT--
ReflectionType: __clone/private allowsNull/public __toString/public
  __clone declared by ReflectionType
ReflectionNamedType: getName/public isBuiltin/public allowsNull/public __toString/public
  __clone declared by ReflectionType
ReflectionExtension: __clone/private __construct/public __toString/public getName/public getVersion/public getFunctions/public getConstants/public getINIEntries/public getClasses/public getClassNames/public getDependencies/public info/public isPersistent/public isTemporary/public
  __clone declared by ReflectionExtension
ReflectionZendExtension: __clone/private __construct/public __toString/public getName/public getVersion/public getAuthor/public getURL/public getCopyright/public
  __clone declared by ReflectionZendExtension
ReflectionReference: fromArrayElement/public,static getId/public __clone/private __construct/private
  __clone declared by ReflectionReference
Method [ <internal:Reflection> public method getURL ] {

  - Parameters [0] {
  }
  - Tentative return [ string ]
}
getName: Error: Internal error: Failed to retrieve the reflection object
getVersion: Error: Internal error: Failed to retrieve the reflection object
getAuthor: Error: Internal error: Failed to retrieve the reflection object
getURL: Error: Internal error: Failed to retrieve the reflection object
getCopyright: Error: Internal error: Failed to retrieve the reflection object
__toString: Error: Internal error: Failed to retrieve the reflection object
