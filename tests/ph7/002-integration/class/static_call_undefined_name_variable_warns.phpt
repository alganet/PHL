--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static call through an undefined name variable warns once the class is known
--FILE--
<?php
class Target {
    public static function hello() { return 'hello'; }
}

function attempt(string $label, Closure $call) {
    try {
        $call();
    } catch (Throwable $e) {
        echo $label, ': ', get_class($e), ': ', $e->getMessage(), "\n";
    }
}

set_error_handler(function (int $no, string $message) {
    echo "handler: $message\n";
    return true;
});
attempt('plain', function () { Target::$missing(); });
attempt('braced', function () { Target::{$missing}(); });
attempt('unknown class', function () { Nowhere::$missing(); });
attempt('null name', function () { $name = null; Target::$name(); });
attempt('read leaves it undefined', function () {
    try { Target::$missing(); } catch (Error) {}
    var_dump(isset($missing), array_key_exists('missing', get_defined_vars()));
});
$name = 'hello';
echo Target::$name(), "\n";

set_error_handler(function (int $no, string $message) {
    throw new RuntimeException($message);
});
attempt('handler throws', function () { Target::$missing(); });
?>
--EXPECT--
handler: Undefined variable $missing
plain: Error: Method name must be a string
handler: Undefined variable $missing
braced: Error: Method name must be a string
unknown class: Error: Class "Nowhere" not found
null name: Error: Method name must be a string
handler: Undefined variable $missing
bool(false)
bool(false)
hello
handler throws: RuntimeException: Undefined variable $missing
