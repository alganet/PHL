--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An eval() of string literals reuses one constant slot per value
--DESCRIPTION--
A nowdoc, each literal piece of a double-quoted or heredoc string, and each
position a nested list destructures took a constant slot of their own on every
compile, where a quoted string or an integer shares one slot per value: a unit
compiled again grew the constant table for the rest of the run (~550 B a
nowdoc, ~320 B a heredoc per compile; php keeps nothing).
--FILE--
<?php
$codes = [
    'nowdoc'      => '$h = <<<\'EOT\'
plain text
EOT;',
    'heredoc'     => '$h = <<<EOT
before {$i} middle $i after
EOT;',
    'interpolated' => '$s = "a{$i}b$i c\t";',
];
foreach ($codes as $name => $code) {
    for ($i = 0; $i < 200; $i++) { eval($code); }
    $m0 = memory_get_usage();
    for ($i = 0; $i < 4000; $i++) { eval($code); }
    $per = (memory_get_usage() - $m0) / 4000;
    echo $name, ': ', $per < 16 ? 'bounded' : "grew $per per round", "\n";
}

/* pieces that share a slot still read as their own text */
$i = 7;
$x = 'x';
var_dump(<<<EOT
same $i same
EOT, "same $i same", "a{$x}a", "a$x" . 'a', <<<'EOT'
same 7 same
EOT);
eval('var_dump("piece $i piece", "piece {$x} piece", <<<\'N\'
piece
N);');
$t = "tab\there";
eval('var_dump("tab\there" === $t, "\x41{$x}\u{42}");');
[$a, [$b, [$c, $d]]] = [1, [2, [3, 4]]];
eval('[$e, [$f, [$g, $h]]] = [5, [6, [7, 8]]];');
var_dump([$a, $b, $c, $d, $e, $f, $g, $h]);
--EXPECT--
nowdoc: bounded
heredoc: bounded
interpolated: bounded
string(11) "same 7 same"
string(11) "same 7 same"
string(3) "axa"
string(3) "axa"
string(11) "same 7 same"
string(13) "piece 7 piece"
string(13) "piece x piece"
string(5) "piece"
bool(true)
string(3) "AxB"
array(8) {
  [0]=>
  int(1)
  [1]=>
  int(2)
  [2]=>
  int(3)
  [3]=>
  int(4)
  [4]=>
  int(5)
  [5]=>
  int(6)
  [6]=>
  int(7)
  [7]=>
  int(8)
}
