--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An exit statement with a call's shape is a call to php 8.4's exit() function
--FILE--
<?php
exit(...);
echo "after the closure exit(...) makes\n";
try {
    exit(1, 2);
} catch (ArgumentCountError $e) {
    echo $e->getMessage(), "\n";
}
try {
    die(code: 1);
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
die(...["by spread\n"]);
echo "unreached\n";
?>
--EXPECT--
after the closure exit(...) makes
exit() expects at most 1 argument, 2 given
Unknown named parameter $code
by spread
