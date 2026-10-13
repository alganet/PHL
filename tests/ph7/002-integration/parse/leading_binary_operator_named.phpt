--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A binary operator with no left operand is the token the parse error names
--DESCRIPTION--
Where an operand belongs, a binary-only operator is where php's parser stops:
`$x = * 2;` is "unexpected token "*"", not the `;` the expression runs into,
with the closer the construct still wants -- `return * 1` expects ";", `[* 1]`
expects "]" -- and the same in a hook's arrow body. A sign, a reference, a
postfix `++` and the operators around them parse as before.
--FILE--
<?php
$f = sys_get_temp_dir() . '/phlt-lbo-' . getmypid() . '.php';
foreach (['$x = * 2;', '$x = 1 + * 2;', 'echo % 2;', '$x = ?? 1;', '$x = == 2;', 'return * 1;',
          '$x = [* 1];', '$a[** 1];', 'if (. 1) {}', 'class LboC { public $x { get => / 1; } }',
          '$i = 1; echo $i++ * 2, -2 ** 2, +2 * 3, "\n";'] as $code) {
    file_put_contents($f, "<?php\n$code\n");
    try {
        include $f;
    } catch (ParseError $e) {
        echo $code, ' => ', $e->getMessage(), "\n";
    }
}
unlink($f);
?>
--EXPECT--
$x = * 2; => syntax error, unexpected token "*"
$x = 1 + * 2; => syntax error, unexpected token "*"
echo % 2; => syntax error, unexpected token "%"
$x = ?? 1; => syntax error, unexpected token "??"
$x = == 2; => syntax error, unexpected token "=="
return * 1; => syntax error, unexpected token "*", expecting ";"
$x = [* 1]; => syntax error, unexpected token "*", expecting "]"
$a[** 1]; => syntax error, unexpected token "**", expecting "]"
if (. 1) {} => syntax error, unexpected token "."
class LboC { public $x { get => / 1; } } => syntax error, unexpected token "/"
2-46
