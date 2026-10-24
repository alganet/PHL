--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stream handle a script tested, compared, cast or interpolated is still closed and freed with its last value -- the conversion gives back the count its copy held -- so opening and dropping handles does not grow memory or leak descriptors
--FILE--
<?php
/* A handle a script tested or printed -- and then let go -- is closed and freed
 * with its last value, as php's is. */
function flat($fn) {
    for ($i = 0; $i < 300; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 3000; $i++) { $fn(); }
    return memory_get_usage() - $m > 65536 ? 'grows' : 'flat';
}
$p = __FILE__;
$cases = [
    'if ($f)' => function () use ($p) { $f = fopen($p, 'r'); if ($f) {} },
    'if (!$f)' => function () use ($p) { $f = fopen($p, 'r'); if (!$f) { return; } },
    '$f == false' => function () use ($p) { $f = fopen($p, 'r'); $x = $f == false; },
    '$f ?: 1' => function () use ($p) { $f = fopen($p, 'r'); $x = $f ?: 1; },
    '(int) $f' => function () use ($p) { $f = fopen($p, 'r'); $x = (int)$f; },
    '"$f"' => function () use ($p) { $f = fopen($p, 'r'); $x = "$f"; },
    'intval($f)' => function () use ($p) { $f = fopen($p, 'r'); $x = intval($f); },
    'while ($f && !feof($f))' => function () use ($p) { $f = fopen($p, 'r'); while ($f && !feof($f)) { fgets($f); } },
];
foreach ($cases as $name => $fn) {
    echo $name, ': ', flat($fn), "\n";
}
/* the value a conversion produced is unchanged */
$f = fopen($p, 'r');
var_dump((bool)$f, (int)$f === get_resource_id($f), "$f" === 'Resource id #' . get_resource_id($f), $f ?: 'no');
fclose($f);
var_dump((bool)$f, is_resource($f));
--EXPECTF--
if ($f): flat
if (!$f): flat
$f == false: flat
$f ?: 1: flat
(int) $f: flat
"$f": flat
intval($f): flat
while ($f && !feof($f)): flat
bool(true)
bool(true)
bool(true)
resource(%d) of type (stream)
bool(true)
bool(false)
