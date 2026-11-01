--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
POLICY DIVERGENCE the scope policy: a lossy float into a union's int member is PHL's TypeError (PHL half)
--DESCRIPTION--
php 8.1 lets the `int` member of a union TAKE a fractional float (or float-string) that fits,
behind its deprecation `Implicit conversion from float 0.5 to int loses precision`; no later
member is asked, so `int|string` given 0.5 is int(0). PHL targets php's NON-deprecated
surface (the scope policy) and refuses the value, as it does for a plain `int`; it used to hand
the union's string member "0.5" instead, a value php never produces.
--SKIPIF--
<?php
if (function_exists('zend_version')) {
    echo "skip PHL half of the twin pair; php's behaviour is in the _zend twin";
}
?>
--FILE--
<?php
function as_text(int|string $value) { return $value; }
function as_flag(int|bool $value) { return $value; }
function show(string $label, callable $fn): void {
    try {
        $out = var_export($fn(), true);
    } catch (\Throwable $e) {
        $out = get_class($e) . ': ' . preg_replace('/, called in .*$/', '', $e->getMessage());
    }
    echo $label, ' => ', $out, "\n";
}
set_error_handler(function ($no, $msg) { throw new ErrorException($msg); }, E_DEPRECATED);
echo "## a fractional float or float-string the int takes is lossy\n";
show('as_text(0.5)', fn() => as_text(0.5));
show('as_text(-2.5)', fn() => as_text(-2.5));
show('as_flag("0.5")', fn() => as_flag("0.5"));
echo "## what the int cannot take, or takes whole, goes on as before\n";
show('as_text(2.0)', fn() => as_text(2.0));
show('as_text(1e20)', fn() => as_text(1e20));
show('as_text("0.5")', fn() => as_text("0.5"));
show('as_flag(1e20)', fn() => as_flag(1e20));
--EXPECT--
## a fractional float or float-string the int takes is lossy
as_text(0.5) => TypeError: as_text(): Argument #1 ($value) must be of type string|int, float given
as_text(-2.5) => TypeError: as_text(): Argument #1 ($value) must be of type string|int, float given
as_flag("0.5") => TypeError: as_flag(): Argument #1 ($value) must be of type int|bool, string given
## what the int cannot take, or takes whole, goes on as before
as_text(2.0) => 2
as_text(1e20) => '1.0E+20'
as_text("0.5") => '0.5'
as_flag(1e20) => true
