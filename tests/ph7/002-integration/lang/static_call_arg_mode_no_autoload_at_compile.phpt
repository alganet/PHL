--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Deciding a static call's argument mode never runs the autoloader while compiling
--DESCRIPTION--
php refuses `C::m($a[])` and `C::m([0][0])` while compiling only when it
already knows C (bound earlier in the file); otherwise the call compiles and
the refusal is a catchable Error when it runs, after C is autoloaded then.
The compiler here asked the autoloader for C, so the class loaded during the
compile and the call became a compile-time fatal of the whole unit.
--FILE--
<?php
spl_autoload_register(function ($c) {
    echo "autoload $c\n";
    eval("class $c { static function m(\$a = 1) { return 'm'; } static function r(&\$a) { return 'r'; } }");
});
eval('function f() { $x = []; return B::m($x[]); } function g() { return C::r([0][0]); }');
echo "compiled\n";
try { echo f(), "\n"; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { echo g(), "\n"; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
?>
--EXPECT--
compiled
autoload B
Error: Cannot use [] for reading
autoload C
Error: Cannot use temporary expression in write context