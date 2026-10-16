--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionConstant names the constant as it was declared
--DESCRIPTION--
getName(), getNamespaceName() and getShortName() answer the constant's
declared name, whatever spelling found it: a leading backslash dropped, the
namespace in its declared case, TRUE/FALSE/NULL upper-case. The public $name
property keeps the spelling the constructor was given, as php's does.
--FILE--
<?php
namespace Foo\Bar { const BAZ = 1; }
namespace {
define('Foo\QUX', 2);
foreach (['\PHP_EOL', 'foo\bar\BAZ', '\FOO\BAR\BAZ', 'foo\QUX', 'true', 'False', 'null', 'E_ALL'] as $n) {
    $r = new ReflectionConstant($n);
    echo $n, ' => ', $r->getName(), ' | ', $r->getNamespaceName(), ' | ', $r->getShortName(), ' | ', $r->name, "\n";
}
echo new ReflectionConstant('foo\bar\BAZ');
}
--EXPECT--
\PHP_EOL => PHP_EOL |  | PHP_EOL | \PHP_EOL
foo\bar\BAZ => Foo\Bar\BAZ | Foo\Bar | BAZ | foo\bar\BAZ
\FOO\BAR\BAZ => Foo\Bar\BAZ | Foo\Bar | BAZ | \FOO\BAR\BAZ
foo\QUX => Foo\QUX | Foo | QUX | foo\QUX
true => TRUE |  | TRUE | true
False => FALSE |  | FALSE | False
null => NULL |  | NULL | null
E_ALL => E_ALL |  | E_ALL | E_ALL
Constant [ int Foo\Bar\BAZ ] { 1 }
