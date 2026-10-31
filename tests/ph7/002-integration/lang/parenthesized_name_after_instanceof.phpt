--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parenthesised name after instanceof is a constant whose value names the class
--FILE--
<?php
namespace N;

class C {}
const K = 'N\C';
const O = 'stdClass';

$o = new C;
var_dump($o instanceof (K), $o instanceof (O), new \stdClass instanceof (O));
var_dump($o instanceof C, $o instanceof \N\C);

foreach (['(C)', '(Undefined)', '(PHP_EOL)'] as $code) {
    try {
        var_dump(eval("namespace N; return new C instanceof $code;"));
    } catch (\Error $e) {
        echo $code, ': ', get_class($e), ': ', json_encode($e->getMessage()), "\n";
    }
}
?>
--EXPECT--
bool(true)
bool(false)
bool(true)
bool(true)
bool(true)
(C): Error: "Undefined constant \"N\\C\""
(Undefined): Error: "Undefined constant \"N\\Undefined\""
bool(false)
