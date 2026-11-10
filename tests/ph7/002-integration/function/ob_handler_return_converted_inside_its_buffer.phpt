--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An output handler's answer is converted while its buffer still takes output: the warning's display is lost, a throw is raised after the buffer is gone
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start(fn($b) => [1]);
echo "x\n";
ob_end_flush();
echo "\n", error_get_last()['message'] ?? 'none', "\n";
try {
    ob_start(fn($b) => new stdClass);
    echo "y\n";
    ob_end_flush();
    echo "not reached\n";
} catch (Error $e) {
    echo "caught: ", $e->getMessage(), " level ", ob_get_level(), "\n";
}
ob_start(fn($b) => NAN);
echo "z\n";
ob_end_flush();
echo "\n", error_get_last()['message'] ?? 'none', "\n";
set_error_handler(function ($n, $s) { echo "handler saw: $s\n"; return true; });
ob_start(fn($b) => [2]);
echo "w\n";
ob_end_flush();
echo "\nend\n";
class S { function __toString(): string { echo "[echo in toString]"; return "S!"; } }
ob_start(fn($b) => new S);
echo "a\n";
ob_end_flush();
echo "\n";
ob_start();
ob_start(fn($b) => [3]);
echo "inner\n";
ob_end_flush();
$got = ob_get_clean();
var_dump($got);
ob_start(fn($b) => new stdClass);
echo "at shutdown\n";
--EXPECT--
Array
Array to string conversion
caught: Object of class stdClass could not be converted to string level 0
NAN
unexpected NAN value was coerced to string
Array
end
S!
string(5) "Array"
