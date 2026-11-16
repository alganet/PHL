--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Folding a class constant into a concatenation never runs the autoloader while compiling
--DESCRIPTION--
php's compiler substitutes `K::C` in a `.` only for a class it already knows;
it never asks an autoloader, which runs when the code does. The fold here
looked the class up WITH the autoloader, so compiling a method could load
(and compile) another file in the middle of its own compile -- and the
literal it was still reading moved under it (a crash on a large program).
--FILE--
<?php
spl_autoload_register(function ($c) {
    echo "autoload $c\n";
    eval("class $c { const K = 'k'; }");
});
eval('class A { function m() { return "x" . B::K; } static function s() { return C::K . "y"; } }');
echo "compiled\n";
echo (new A)->m(), "\n";
echo A::s(), "\n";
echo "x" . B::K, "\n";
?>
--EXPECT--
compiled
autoload B
xk
autoload C
ky
xk