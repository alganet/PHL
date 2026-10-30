--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_unshift() inside a by-reference foreach keeps the walk on its element
--FILE--
<?php
function walk(array $a, int $prepend) {
    $n = 0;
    foreach ($a as $k => &$v) {
        echo "$k=$v ";
        $values = [];
        for ($i = 0; $i < $prepend; $i++) $values[] = "new.$n.$i";
        array_unshift($a, ...$values);
        if (++$n > 5) { echo "stuck"; break; }
    }
    unset($v);
    echo "\n", json_encode($a), "\n";
}
walk(['v.0'], 1);
walk(['v.0', 'v.1'], 1);
walk(['v.0', 'v.1', 'v.2'], 2);
// an append still reaches a walk standing on the last element
$a = ['v.0'];
$n = 0;
foreach ($a as $k => &$v) {
    echo "$k=$v ";
    if ($n++ < 2) $a[] = "pushed.$n";
}
echo "\n";
?>
--EXPECT--
0=v.0 
["new.0.0","v.0"]
0=v.0 2=v.1 
["new.1.0","new.0.0","v.0","v.1"]
0=v.0 3=v.1 6=v.2 
["new.2.0","new.2.1","new.1.0","new.1.1","new.0.0","new.0.1","v.0","v.1","v.2"]
0=v.0 1=pushed.1 2=pushed.2 
