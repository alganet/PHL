--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array literal appending past PHP_INT_MAX throws and stops
--FILE--
<?php
$top = PHP_INT_MAX;
try {
    $list = [$top => "last", "one more"];
    echo "not reached\n";
    var_dump($list);
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
function withRef() {
    $top = PHP_INT_MAX;
    $v = 1;
    return [$top => "last", &$v];
}
try {
    withRef();
    echo "not reached\n";
} catch (Error $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
function withDefault($opts = [PHP_INT_MAX => 1, 2]) {
    echo "not reached\n";
}
try {
    withDefault();
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
echo "done\n";
--EXPECT--
Cannot add element to the array as the next element is already occupied
Error: Cannot add element to the array as the next element is already occupied
Cannot add element to the array as the next element is already occupied
done
