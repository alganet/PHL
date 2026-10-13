--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static or global list that runs on expects "," or ";"
--DESCRIPTION--
php reads `static` and `global` as lists of declarators: one that is complete
and runs on is "expecting "," or ";"", at file scope and in a function alike,
and after a comma only a variable may follow ("expecting variable"). A first
declarator that is no variable keeps php's "expecting "::"", the parser still
being open to `static::` there.
--FILE--
<?php
$f = sys_get_temp_dir() . '/phlt-sgl-' . getmypid() . '.php';
foreach (['static $x 1;', 'static $x = 1 2;', 'static $x, 1;', 'static FOO;', 'global $x 1;',
          'function f() { static $x 1; }', 'function f() { static $x = 1 2; }',
          'function f() { static $a, 1; }', 'function f() { global $x 1; }'] as $code) {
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
static $x 1; => syntax error, unexpected integer "1", expecting "," or ";"
static $x = 1 2; => syntax error, unexpected integer "2", expecting "," or ";"
static $x, 1; => syntax error, unexpected integer "1", expecting variable
static FOO; => syntax error, unexpected identifier "FOO", expecting "::"
global $x 1; => syntax error, unexpected integer "1", expecting "," or ";"
function f() { static $x 1; } => syntax error, unexpected integer "1", expecting "," or ";"
function f() { static $x = 1 2; } => syntax error, unexpected integer "2", expecting "," or ";"
function f() { static $a, 1; } => syntax error, unexpected integer "1", expecting variable
function f() { global $x 1; } => syntax error, unexpected integer "1", expecting "," or ";"
