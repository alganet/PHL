--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
eval, include and require take the line their operand starts on
--FILE--
<?php
function site(Throwable $e) {
    preg_match('/\((\d+)\) : eval\(\)\'d code$/', $e->getFile(), $m);
    return "eval site line " . ($m[1] ?? '?') . ", frame line " . $e->getTrace()[0]['line'];
}
try { eval(
    "throw new Exception;"
); } catch (Exception $e) { echo site($e), "\n"; }
try { eval(<<<'CODE'
throw new Exception;
CODE); } catch (Exception $e) { echo site($e), "\n"; }
$code = "throw new Exception;";
try { eval(

    $code); } catch (Exception $e) { echo site($e), "\n"; }
try { eval("throw new Exception;"); } catch (Exception $e) { echo site($e), "\n"; }
set_error_handler(function ($no, $str, $file, $line) { echo "warning on line $line\n"; return true; });
include(

    "no/such/file.php"
);
include_once
    "no/such/other.php";
--EXPECT--
eval site line 7, frame line 7
eval site line 10, frame line 10
eval site line 15, frame line 15
eval site line 16, frame line 16
warning on line 20
warning on line 20
warning on line 23
warning on line 23
