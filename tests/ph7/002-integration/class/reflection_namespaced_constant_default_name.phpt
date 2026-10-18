--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A namespaced unqualified constant default is reported by its namespaced name
--FILE--
<?php
// In a namespace an unqualified constant is reported by the name php resolves
// first (NS\K, NS\PHP_EOL), and an imported one by its full name; a fully
// qualified \X is X. The global fallback is only the run time's.
namespace Other { const Q = 1; }
namespace NS {
use const Other\Q;
const K = 3;
function f($a = K, $b = \PHP_EOL, $c = PHP_EOL, $d = namespace\K, $q = Q, $s = SORT_ASC,
    $t = [Q], $f = K + 1, $h = M_PI, $i = \E_ALL, $k = true, $l = null, $o = __LINE__, $p = __NAMESPACE__) {}
foreach ((new \ReflectionFunction('NS\f'))->getParameters() as $p) {
    if ($p->getPosition() < 6) {
        var_dump($p->isDefaultValueConstant(), $p->getDefaultValueConstantName());
    }
    echo $p, "\n";
}
}
--EXPECT--
bool(true)
string(4) "NS\K"
Parameter #0 [ <optional> $a = NS\K ]
bool(true)
string(7) "PHP_EOL"
Parameter #1 [ <optional> $b = PHP_EOL ]
bool(true)
string(10) "NS\PHP_EOL"
Parameter #2 [ <optional> $c = NS\PHP_EOL ]
bool(true)
string(4) "NS\K"
Parameter #3 [ <optional> $d = NS\K ]
bool(true)
string(7) "Other\Q"
Parameter #4 [ <optional> $q = Other\Q ]
bool(true)
string(11) "NS\SORT_ASC"
Parameter #5 [ <optional> $s = NS\SORT_ASC ]
Parameter #6 [ <optional> $t = [Other\Q] ]
Parameter #7 [ <optional> $f = NS\K + 1 ]
Parameter #8 [ <optional> $h = NS\M_PI ]
Parameter #9 [ <optional> $i = E_ALL ]
Parameter #10 [ <optional> $k = true ]
Parameter #11 [ <optional> $l = NULL ]
Parameter #12 [ <optional> $o = 10 ]
Parameter #13 [ <optional> $p = 'NS' ]
