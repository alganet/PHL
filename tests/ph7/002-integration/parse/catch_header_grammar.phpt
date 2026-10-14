--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A catch header is judged by php's grammar: a stray token named whole with its closer, the brace after it, no scope word
--FILE--
<?php
$codes = [
    'try {} catch ($e) {}',
    'try {} catch (E $e $f) {}',
    'try {} catch (E "s") {}',
    "try {} catch (E 'x') {}",
    'try {} catch (E 1.5) {}',
    'try {} catch (E | $x $e) {}',
    'try {} catch (E $e, $f) {}',
    'try {} catch (E $$e) {}',
    'try {} catch E $e {}',
    'try {} catch (E $e) ;',
    'try {} catch (E $e) 1;',
    'function g() { try { yield 1; } catch (E $e) ; }',
    'try { throw new Exception("m"); } catch (LogicException|Exception $e) { echo $e->getMessage(), "\n"; }',
];
foreach ($codes as $code) {
    try {
        eval($code);
    } catch (ParseError $e) {
        echo $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
syntax error, unexpected variable "$e"
syntax error, unexpected variable "$f", expecting ")"
syntax error, unexpected double-quoted string "s", expecting ")"
syntax error, unexpected single-quoted string "x", expecting ")"
syntax error, unexpected floating-point number "1.5", expecting ")"
syntax error, unexpected variable "$x"
syntax error, unexpected token ",", expecting ")"
syntax error, unexpected token "$", expecting ")"
syntax error, unexpected identifier "E", expecting "("
syntax error, unexpected token ";", expecting "{"
syntax error, unexpected integer "1", expecting "{"
syntax error, unexpected token ";", expecting "{"
m
