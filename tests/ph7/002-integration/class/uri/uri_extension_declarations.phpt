--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The uri extension declares its classes, enum and exceptions the way php's does
--FILE--
<?php
var_dump(extension_loaded('uri'));
$classes = (new ReflectionExtension('uri'))->getClassNames();
echo implode(", ", array_filter($classes, fn ($c) => !str_starts_with($c, 'Uri\\WhatWg\\'))), "\n";
foreach (['Uri\UriException', 'Uri\UriError', 'Uri\InvalidUriException'] as $c) {
    echo $c, " extends ", get_parent_class($c), "\n";
}
var_dump(Uri\UriComparisonMode::cases());
$r = new ReflectionClass(Uri\Rfc3986\Uri::class);
var_dump($r->isFinal(), $r->isReadOnly(), $r->isInternal(), $r->getExtensionName(), count($r->getMethods()), $r->getProperties());
echo $r->getMethod('equals'), $r->getMethod('parse');
try {
    $r->newInstanceWithoutConstructor();
} catch (ReflectionException $e) {
    echo $e->getMessage(), "\n";
}
try {
    $o = new Uri\Rfc3986\Uri("x");
    $o->dyn = 1;
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
--EXPECT--
bool(true)
Uri\Rfc3986\Uri, Uri\UriComparisonMode, Uri\UriException, Uri\UriError, Uri\InvalidUriException
Uri\UriException extends Exception
Uri\UriError extends Error
Uri\InvalidUriException extends Uri\UriException
array(2) {
  [0]=>
  enum(Uri\UriComparisonMode::IncludeFragment)
  [1]=>
  enum(Uri\UriComparisonMode::ExcludeFragment)
}
bool(true)
bool(true)
bool(true)
string(3) "uri"
int(33)
array(0) {
}
Method [ <internal:uri> public method equals ] {

  - Parameters [2] {
    Parameter #0 [ <required> Uri\Rfc3986\Uri $uri ]
    Parameter #1 [ <optional> Uri\UriComparisonMode $comparisonMode = Uri\UriComparisonMode::ExcludeFragment ]
  }
  - Return [ bool ]
}
Method [ <internal:uri> static public method parse ] {

  - Parameters [2] {
    Parameter #0 [ <required> string $uri ]
    Parameter #1 [ <optional> ?Uri\Rfc3986\Uri $baseUrl = null ]
  }
  - Return [ ?static ]
}
Class Uri\Rfc3986\Uri is an internal class marked as final that cannot be instantiated without invoking its constructor
Cannot create dynamic property Uri\Rfc3986\Uri::$dyn
