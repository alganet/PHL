--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize() holds a declared property to its type, strictly
--FILE--
<?php
class A { public int $x; private ?A $p = null; protected string $s = ""; }
class B { public float $f = 0; public ?int $n = 1; public int|string $u = 0; public bool $b = false; public array $a = []; public ?B $o = null; public mixed $m; public iterable $it = []; }
$payloads = [
    'O:1:"A":1:{s:1:"x";s:3:"abc";}', 'O:1:"A":1:{s:1:"x";s:2:"12";}', 'O:1:"A":1:{s:1:"x";i:12;}',
    'O:1:"A":1:{s:4:"' . "\0A\0p" . '";i:5;}', 'O:1:"A":1:{s:4:"' . "\0*\0s" . '";a:0:{}}',
    'O:1:"A":1:{s:1:"x";d:1.5;}', 'O:1:"A":1:{s:1:"x";d:2;}',
    'O:1:"B":1:{s:1:"f";i:3;}', 'O:1:"B":1:{s:1:"f";d:2;}', 'O:1:"B":1:{s:1:"n";N;}', 'O:1:"B":1:{s:1:"u";d:1.5;}',
    'O:1:"B":1:{s:1:"b";i:1;}', 'O:1:"B":1:{s:1:"a";s:0:"";}', 'O:1:"B":1:{s:1:"o";O:1:"B":0:{}}',
    'O:1:"B":1:{s:1:"o";O:8:"stdClass":0:{}}', 'O:1:"B":1:{s:1:"m";N;}', 'O:1:"B":1:{s:2:"it";a:0:{}}',
    'O:9:"Exception":1:{s:19:"' . "\0Exception\0previous" . '";O:8:"stdClass":0:{}}',
];
foreach ($payloads as $s) {
    try {
        $o = unserialize($s);
        echo "ok ", get_class($o), "\n";
    } catch (Throwable $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
TypeError: Cannot assign string to property A::$x of type int
TypeError: Cannot assign string to property A::$x of type int
ok A
TypeError: Cannot assign int to property A::$p of type ?A
TypeError: Cannot assign array to property A::$s of type string
TypeError: Cannot assign float to property A::$x of type int
TypeError: Cannot assign float to property A::$x of type int
ok B
ok B
ok B
TypeError: Cannot assign float to property B::$u of type string|int
TypeError: Cannot assign int to property B::$b of type bool
TypeError: Cannot assign string to property B::$a of type array
ok B
TypeError: Cannot assign stdClass to property B::$o of type ?B
ok B
ok B
TypeError: Cannot assign stdClass to property Exception::$previous of type ?Throwable
