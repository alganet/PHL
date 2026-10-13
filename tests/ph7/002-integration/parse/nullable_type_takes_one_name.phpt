--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ? type takes exactly one name: a group, an intersection or a union after it is php's parse error
--FILE--
<?php
$codes = [
    'function f1(?(A&B) $x) {}',
    'function f2(): ?(A&B) {}',
    'class C3 { public ?(A&B) $x; }',
    'function f4(?A&B $x) {}',
    'function f5(): ?A&B {}',
    'function f6(): ?A|B {}',
    'interface I7 { function f(): ?A&B; }',
    'class C8 { const ?A&B X = 1; }',
    '$f9 = fn(): ?A&B => 1;',
    'function f10((?A&B)|null $x) {}',
    'function f11(int|?A $x) {}',
    'function f12(A&?B $x) {}',
    'function f13(?\A\B&C $x) {}',
    'function f14(?A &...$x) { return count($x); }',
];
foreach ($codes as $code) {
    try {
        eval($code);
        echo "compiled\n";
    } catch (ParseError $e) {
        echo $e->getMessage(), "\n";
    }
}
echo f14(), "\n";
?>
--EXPECT--
syntax error, unexpected token "("
syntax error, unexpected token "("
syntax error, unexpected token "("
syntax error, unexpected token "&", expecting variable
syntax error, unexpected token "&", expecting "{"
syntax error, unexpected token "|", expecting "{"
syntax error, unexpected token "&", expecting ";" or "{"
syntax error, unexpected token "&"
syntax error, unexpected token "&", expecting "=>"
syntax error, unexpected token "?"
syntax error, unexpected token "?"
syntax error, unexpected token "?"
syntax error, unexpected token "&", expecting variable
compiled
0
