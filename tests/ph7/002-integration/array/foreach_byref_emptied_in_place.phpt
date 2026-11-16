--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Emptying the live map of a by-ref foreach in place ends the loop cleanly (regression: dangling private cursor read freed nodes); a fresh insert resumes it
--FILE--
<?php
// A by-reference foreach whose body empties the very array it walks (every
// key unset in place) ends the loop cleanly; a fresh append resumes it.
function erase(array &$a) { foreach (array_keys($a) as $k) { unset($a[$k]); } }
$a = [1, 2, 3];
foreach ($a as &$v) {
    echo $v, ",";
    erase($a);
}
unset($v);
echo "end,", count($a), "\n";

$b = [1, 2, 3];
$n = 0;
foreach ($b as &$w) {
    echo $w, ",";
    erase($b);
    if ($n++ < 2) {
        $b[] = 99;
    }
}
unset($w);
echo "end,", count($b), "\n";

// ...and emptied by array_splice() in place
$c = [1, 2, 3];
foreach ($c as &$x) {
    echo $x, ",";
    array_splice($c, 0);
}
unset($x);
echo "end,", count($c), "\n";
--EXPECT--
1,end,0
1,99,99,end,0
1,end,0
