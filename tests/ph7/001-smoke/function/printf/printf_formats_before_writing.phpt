--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
printf(), vprintf(), fprintf() and vfprintf() format the whole string before writing it, so a conversion's warning comes first
--FILE--
<?php
/* php's printf family formats the whole string first and writes it once, so a
 * warning a conversion raises comes out before any of the text -- under output
 * buffering too -- and fprintf() answers the formatted length whatever the
 * stream did with it. */
set_error_handler(function ($no, $str) { echo "[W:$str]"; return true; });
$pfR = printf("a%db%sc\n", NAN, [1]);
echo "<$pfR>\n";
$pfR = vprintf("p%dq\n", [INF]);
echo "<$pfR>\n";
$pfOut = fopen('php://output', 'w');
$pfR = fprintf($pfOut, "m%dn\n", 1e30);
echo "<$pfR>\n";
$pfR = vfprintf($pfOut, "m%dn\n", [-INF]);
echo "<$pfR>\n";
ob_start();
printf("%s%d", "ab", INF);
echo json_encode(ob_get_clean()), "\n";
$pfMem = fopen('php://memory', 'w+');
var_dump(fprintf($pfMem, "%s-%d", "ab", 1e30));
rewind($pfMem);
var_dump(stream_get_contents($pfMem));
?>
--EXPECT--
[W:The float NAN is not representable as an int, cast occurred][W:Array to string conversion]a0bArrayc
<10>
[W:The float INF is not representable as an int, cast occurred]p0q
<4>
[W:The float 1.0E+30 is not representable as an int, cast occurred]m5076964154930102272n
<22>
[W:The float -INF is not representable as an int, cast occurred]m0n
<4>
"[W:The float INF is not representable as an int, cast occurred]ab0"
[W:The float 1.0E+30 is not representable as an int, cast occurred]int(22)
string(22) "ab-5076964154930102272"
