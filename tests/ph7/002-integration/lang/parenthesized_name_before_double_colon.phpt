--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parenthesised name before :: is a constant whose value names the class
--FILE--
<?php
namespace N;

class C {
    const A = 'constant';
    public static $s = 'static';
    public static function m() { return 'method'; }
}
const K = 'N\C';

echo (K)::A, ' ', (K)::$s, ' ', (K)::m(), "\n";
(K)::$s = 'written';
echo C::$s, "\n";
var_dump((K)::{'A'});
$f = (K)::m(...);
echo $f(), "\n";
// a literal in the group is still a name, taken as written
var_dump(("C")::class, ("\\N\\C")::class, ("N" . "\\C")::class);

foreach (['(C)::A', '(Undefined)::A', '(PHP_EOL)::A', '(K)::class', '("C")::A'] as $code) {
    try {
        eval("namespace N; return $code;");
    } catch (\Error $e) {
        // (PHP_EOL is "\r\n" on Windows)
        echo $code, ': ', get_class($e), ': ', json_encode(str_replace("\r\n", "\n", $e->getMessage())), "\n";
    }
}
?>
--EXPECT--
constant static method
written
string(8) "constant"
method
string(1) "C"
string(3) "N\C"
string(3) "N\C"
(C)::A: Error: "Undefined constant \"N\\C\""
(Undefined)::A: Error: "Undefined constant \"N\\Undefined\""
(PHP_EOL)::A: Error: "Class \"\n\" not found"
(K)::class: TypeError: "Cannot use \"::class\" on string"
("C")::A: Error: "Class \"C\" not found"
