--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A malformed declare head is refused at the token that breaks php's grammar
--DESCRIPTION--
php reads `declare ( name = expr {, name = expr} )` and names the first token
that breaks it, with what it wanted: an identifier (a reserved word is not
one), "=", or "," or ")" once a value is complete. Input that ends inside the
parenthesis is the scanner's "Unclosed '('".
--FILE--
<?php
$f = sys_get_temp_dir() . '/phlt-dhg-' . getmypid() . '.php';
foreach (['declare(ticks=1 {', 'declare(ticks=1;', 'declare(ticks=1 echo 1;', 'declare(ticks=1, {',
          'declare(1)', 'declare(x)', 'declare(class=1)', 'declare(ticks=1,)', 'declare(ticks=1 2)',
          'declare(ticks=)', 'declare(strict_types=1 $x', 'declare(ticks="x" {', 'declare(ticks=[1, 2] {',
          'declare(ticks=1 + )', 'declare(ticks=1', 'declare(', 'declare(ticks=(1)'] as $code) {
    file_put_contents($f, "<?php\n$code\n");
    try {
        include $f;
    } catch (ParseError $e) {
        echo $code, ' => ', $e->getMessage(), ' @', $e->getLine(), "\n";
    }
}
unlink($f);
?>
--EXPECT--
declare(ticks=1 { => syntax error, unexpected token "{", expecting "," or ")" @2
declare(ticks=1; => syntax error, unexpected token ";", expecting "," or ")" @2
declare(ticks=1 echo 1; => syntax error, unexpected token "echo", expecting "," or ")" @2
declare(ticks=1, { => syntax error, unexpected token "{", expecting identifier @2
declare(1) => syntax error, unexpected integer "1", expecting identifier @2
declare(x) => syntax error, unexpected token ")", expecting "=" @2
declare(class=1) => syntax error, unexpected token "class", expecting identifier @2
declare(ticks=1,) => syntax error, unexpected token ")", expecting identifier @2
declare(ticks=1 2) => syntax error, unexpected integer "2", expecting "," or ")" @2
declare(ticks=) => syntax error, unexpected token ")" @2
declare(strict_types=1 $x => syntax error, unexpected variable "$x", expecting "," or ")" @2
declare(ticks="x" { => syntax error, unexpected token "{", expecting "," or ")" @2
declare(ticks=[1, 2] { => syntax error, unexpected token "{", expecting "," or ")" @2
declare(ticks=1 + ) => syntax error, unexpected token ")" @2
declare(ticks=1 => Unclosed '(' on line 2 @3
declare( => Unclosed '(' on line 2 @3
declare(ticks=(1) => Unclosed '(' on line 2 @3
