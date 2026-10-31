--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The constant expression frame of an evaluation constant() started is inner to constant()
--FILE--
<?php
spl_autoload_register(function ($c) { throw new Exception("load $c"); });
class Foo {
    const A = Foo::B;
    const B = Foo::A;
    const C = UNDEF_C . "x";
    const D = Missing::Y + 1;
}
function show(Throwable $e) {
    echo $e->getMessage(), " @", $e->getLine(), "\n";
    foreach ($e->getTrace() as $f) {
        echo "  ", preg_replace('/\{closure:.*\}/', '{closure}', $f["function"]), " @", $f["line"] ?? "-", "\n";
    }
}
foreach (['Foo::B', 'Foo::C', 'Foo::D'] as $name) {
    try { constant($name); } catch (Throwable $e) { show($e); }
}
--EXPECT--
Cannot declare self-referencing constant Foo::B @4
  [constant expression] @16
  constant @16
Undefined constant "UNDEF_C" @6
  [constant expression] @16
  constant @16
load Missing @2
  {closure} @-
  constant @16
