--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
declare directives: an unknown name warns, and a ticks value must be a literal
--DESCRIPTION--
A directive php does not know is "Unsupported declare 'name'" -- a compile
warning, spelled as written -- and the statement goes on. A `ticks` value is
a LITERAL: one number or string, however many parentheses wrap it; a sign, a
constant, `true`, an array or an expression is "declare(ticks) value must be a
literal". A value may still be any expression to the parser, and the
directives after it are read.
--INI--
display_errors=1
log_errors=0
--FILE--
<?php
$f = sys_get_temp_dir() . '/phlt-ddv-' . getmypid() . '.php';
register_shutdown_function(fn() => @unlink($f));
foreach (['declare(foo=1);', 'declare(FOO=1, ticks=2);', 'declare(ticks=(1));', 'declare(ticks="1");',
          'declare(ticks=1.5) { }', "declare(ticks=<<<X\n1\nX);", 'declare(ticks=-1);'] as $code) {
    echo $code, "\n";
    file_put_contents($f, "<?php\n$code\n");
    include $f;
}
echo "unreached\n";
?>
--EXPECTF--
declare(foo=1);

Warning: Unsupported declare 'foo' in %s on line 2
declare(FOO=1, ticks=2);

Warning: Unsupported declare 'FOO' in %s on line 2
declare(ticks=(1));
declare(ticks="1");
declare(ticks=1.5) { }
declare(ticks=<<<X
1
X);
declare(ticks=-1);

Fatal error: declare(ticks) value must be a literal in %s on line 2
Stack trace:
#0 {main}
