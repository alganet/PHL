--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Inline text ticks like the echo statement it is to php, <?= and print too -- but an empty run between ?> and <?php is no statement and does not
--FILE--
<?php
declare(ticks=1);
register_tick_function(function () { echo "T"; });
echo "[";
?>html<?php echo "x"; ?><?= "short" ?>
<?php
print "p";
switch (2) { case 1: echo "1"; case 2: echo "2"; case 3: echo "3"; break; }
switch (9) { default: }
for ($i = 0; $i < 2; $i++) { for ($j = 0; $j < 2; $j++) { if ($j) continue 2; if ($i) break 2; echo "$i$j"; } }
function early($a) { if ($a) { return "r"; } echo "n"; return "e"; }
echo early(1), early(0);
while (false) { echo "never"; }
$k = 0; while (++$k < 3): echo "w"; endwhile;
class D { function __destruct() { echo "d"; } }
new D;
$u = [1, 2]; [$p1, $p2] = $u; list(, $q) = $u;
$s = <<<EOT
heredoc
EOT;
echo $s;
echo "]\n";
--EXPECT--
T[ThtmlTxTshortTpT2T3TT00TTrTnTeTTTwTwTTdTTTTTTheredocT]
T