--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
"Unclosed '('" names the parenthesis's line only when the input ends on another
--DESCRIPTION--
php's scanner reports a bracket the input never closed where the input ends,
and adds " on line N" for the bracket only when that is a different line: a
file that stops on the bracket's own line says just "Unclosed '('". The same
for a declare head and for __halt_compiler.
--FILE--
<?php
$f = sys_get_temp_dir() . '/phlt-ups-' . getmypid() . '.php';
foreach (['declare(ticks=1', "declare(ticks=1\n", 'declare(', "declare(ticks=(1\n\n",
          '__halt_compiler(', "__halt_compiler(\n"] as $code) {
    file_put_contents($f, "<?php\n$code");
    try {
        include $f;
    } catch (ParseError $e) {
        echo json_encode($code), ' => ', $e->getMessage(), ' @', $e->getLine(), "\n";
    }
}
unlink($f);
?>
--EXPECT--
"declare(ticks=1" => Unclosed '(' @2
"declare(ticks=1\n" => Unclosed '(' on line 2 @3
"declare(" => Unclosed '(' @2
"declare(ticks=(1\n\n" => Unclosed '(' on line 2 @4
"__halt_compiler(" => Unclosed '(' @2
"__halt_compiler(\n" => Unclosed '(' on line 2 @3
