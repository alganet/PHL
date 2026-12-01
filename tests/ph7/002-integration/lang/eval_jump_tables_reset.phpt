--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An eval() of a throw expression or a goto keeps nothing per compile
--DESCRIPTION--
A throw expression at a unit's top level left its forward jump on the code
generator's global block, which no compile ever cleared, and every label and
goto copied its name for a table that is reset without freeing it: a unit
compiled again grew by them for the rest of the run, where php keeps nothing.
--FILE--
<?php
$codes = [
    'throw expression' => '$z = $i >= 0 ? 1 : throw new Exception;',
    'two throws'       => '$z = $i ?? throw new Exception; $y = $i < 0 ? throw new LogicException : 2;',
    'goto'             => 'goto skip; $z = 1; skip: $z = 2;',
    'goto back'        => '$n = 0; again: $n++; if ($n < 3) goto again;',
];
foreach ($codes as $name => $code) {
    for ($i = 0; $i < 200; $i++) { eval($code); }
    $m0 = memory_get_usage();
    for ($i = 0; $i < 4000; $i++) { eval($code); }
    $per = (memory_get_usage() - $m0) / 4000;
    echo $name, ': ', $per < 16 ? 'bounded' : "grew $per per round", "\n";
}

/* a throw expression still lands where it should, unit after unit */
for ($i = 0; $i < 3; $i++) {
    try {
        eval('$v = $i > 0 ? throw new RuntimeException("at $i") : "fine";');
        echo "no throw: $v\n";
    } catch (RuntimeException $e) {
        echo "caught: ", $e->getMessage(), "\n";
    }
}
function viaEval($x) { return eval('return $x ?? throw new InvalidArgumentException("null");'); }
var_dump(viaEval(5));
try { viaEval(null); } catch (InvalidArgumentException $e) { echo "caught: ", $e->getMessage(), "\n"; }
/* ...and a goto its label */
echo eval('$s = ""; $k = 0; loop: $s .= $k; if (++$k < 4) goto loop; return $s;'), "\n";
echo eval('goto out; return "skipped"; out: return "out";'), "\n";
--EXPECT--
throw expression: bounded
two throws: bounded
goto: bounded
goto back: bounded
no throw: fine
caught: at 1
caught: at 2
int(5)
caught: null
0123
out
