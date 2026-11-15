--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
serialize() writes an element holding the very array being written as N;
--FILE--
<?php
// A reference held once is read through, and when it holds the array being
// written php writes N; for it -- a value that still takes a number, so a
// later R: counts past it. A reference something else still holds is a real
// back-reference.
$a = []; $a['k'] = &$a; $b = $a; unset($a);
echo serialize($b), "\n";
$a = [5]; $a[1] = &$a; $a[2] = &$a; $b = $a; unset($a);
echo serialize($b), "\n";
$x = 1;
$a = [&$x]; $a[1] = &$a; $a[2] = &$x; $b = $a; unset($a);
echo serialize($b), "\n";
echo serialize([unserialize('a:1:{s:1:"k";R:1;}')]), "\n";
$v = unserialize('a:3:{i:0;s:1:"x";i:1;R:1;i:2;R:2;}');
echo serialize($v), "\n";
$a = [5]; $a[1] = &$a;   // $a still holds the reference
echo serialize($a), "\n";
$o = new stdClass; $o->p = []; $o->p['self'] = &$o->p; $c = $o->p; $o->p = null;
echo serialize($c), "\n";
?>
--EXPECT--
a:1:{s:1:"k";N;}
a:3:{i:0;i:5;i:1;a:3:{i:0;i:5;i:1;R:3;i:2;R:3;}i:2;R:3;}
a:3:{i:0;i:1;i:1;N;i:2;R:2;}
a:1:{i:0;a:1:{s:1:"k";N;}}
a:3:{i:0;s:1:"x";i:1;N;i:2;R:2;}
a:2:{i:0;i:5;i:1;a:2:{i:0;i:5;i:1;R:3;}}
a:1:{s:4:"self";N;}
