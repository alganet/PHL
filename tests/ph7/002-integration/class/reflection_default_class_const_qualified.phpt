--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Reflection prints a namespaced class constant in a default fully qualified
--FILE--
<?php
namespace App {
    use Lib\Settings as Cfg;
    class Bar { const BAZ = 1; }
    function f($a = Bar::BAZ, $b = \App\Bar::BAZ, $c = [Bar::BAZ], $d = Bar::BAZ + 1,
        $e = namespace\Bar::BAZ, $f = Cfg::MODE, $g = \PHP_EOL) {}
}
namespace Lib {
    class Settings { const MODE = 'm'; }
}
namespace {
    class Plain { const K = 2; }
    function g($a = Plain::K, $b = [Plain::K]) {}
    foreach ((new ReflectionFunction('App\f'))->getParameters() as $p) {
        echo $p, "\n";
    }
    foreach ((new ReflectionFunction('g'))->getParameters() as $p) {
        echo $p, "\n";
    }
    var_dump((new ReflectionFunction('App\f'))->getParameters()[0]->getDefaultValueConstantName());
}
?>
--EXPECT--
Parameter #0 [ <optional> $a = \App\Bar::BAZ ]
Parameter #1 [ <optional> $b = \App\Bar::BAZ ]
Parameter #2 [ <optional> $c = [\App\Bar::BAZ] ]
Parameter #3 [ <optional> $d = \App\Bar::BAZ + 1 ]
Parameter #4 [ <optional> $e = \App\Bar::BAZ ]
Parameter #5 [ <optional> $f = \Lib\Settings::MODE ]
Parameter #6 [ <optional> $g = PHP_EOL ]
Parameter #0 [ <optional> $a = Plain::K ]
Parameter #1 [ <optional> $b = [Plain::K] ]
string(12) "App\Bar::BAZ"
