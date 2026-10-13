--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach target is read as php's grammar reads it: a stray token after it, an empty one, a non-variable
--FILE--
<?php
$codes = [
    'foreach ([] as $v 2) {}',
    'foreach ([] as $k 2 => $v) {}',
    'foreach ([] as $v;) {}',
    'foreach ([] as $v ?? 1) {}',
    'foreach ([] as $v->m() 2) {}',
    'foreach ([] as $v{0}) {}',
    'foreach ([] as [$a] 2) {}',
    'foreach ([] as list($a) = 1) {}',
    'foreach ([] as $v => $w => $x) {}',
    'foreach ([] as $v =>) {}',
    'foreach ([] as) {}',
    'foreach ([] as 1 => $v) {}',
    'foreach ([] as &[$a] => $v) {}',
    'foreach ([[1, 2]] as $k => [$a, $b]) { echo $a + $b, "\n"; }',
];
foreach ($codes as $code) {
    try {
        eval($code);
        echo "compiled\n";
    } catch (ParseError $e) {
        echo $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
syntax error, unexpected integer "2", expecting "->" or "?->" or "["
syntax error, unexpected integer "2", expecting "->" or "?->" or "["
syntax error, unexpected token ";", expecting "->" or "?->" or "["
syntax error, unexpected token "??", expecting "->" or "?->" or "["
syntax error, unexpected integer "2", expecting "->" or "?->" or "["
syntax error, unexpected token "{", expecting "->" or "?->" or "["
syntax error, unexpected integer "2", expecting "->" or "?->" or "["
syntax error, unexpected token "=", expecting "=>" or ")"
syntax error, unexpected token "=>", expecting ")"
syntax error, unexpected token ")"
syntax error, unexpected token ")"
syntax error, unexpected integer "1"
syntax error, unexpected token "=>", expecting "->" or "?->" or "["
3
compiled
