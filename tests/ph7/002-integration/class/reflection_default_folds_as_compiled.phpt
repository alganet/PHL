--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property default php could fold prints its value: a known class constant, an engine constant named globally, never an unqualified one in a namespace
--FILE--
<?php
namespace N;
class K { const C = 1; }
class Q {
    public $a = PHP_EOL;
    public $b = \PHP_EOL;
    public $c = K::C;
    public static $s = [K::C, NOPE2];
}
// PHP_EOL is "\r\n" on Windows; the export spells it escaped, so fold that one
echo new \ReflectionProperty(Q::class, 'a'), str_replace("'\\r\\n'", "'\\n'", (string) new \ReflectionProperty(Q::class, 'b')), new \ReflectionProperty(Q::class, 'c'), new \ReflectionProperty(Q::class, 's');
--EXPECT--
Property [ public $a = N\PHP_EOL ]
Property [ public $b = '\n' ]
Property [ public $c = 1 ]
Property [ public static $s = [1, N\NOPE2] ]
