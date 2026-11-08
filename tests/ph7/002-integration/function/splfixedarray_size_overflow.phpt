--TEST--
SplFixedArray refuses a size whose largest key overflows, and a size whose bytes overflow, as php does
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
zend.exception_ignore_args=1
--FILE--
<?php
foreach ([[PHP_INT_MAX => 'foo'], [-1 => 'neg'], ['k' => 'str'], [3 => 'a', 1 => 'b']] as $array) {
    try {
        $f = SplFixedArray::fromArray($array);
        echo get_class($f), ' size ', $f->getSize(), "\n";
    } catch (InvalidArgumentException $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}
$f = new SplFixedArray(1);
echo "size ", $f->getSize(), "\n";
$f->setSize(0x2000000000000001);
echo "unreached\n";
--EXPECTF--
InvalidArgumentException: integer overflow detected
InvalidArgumentException: array must contain only positive integer keys
InvalidArgumentException: array must contain only positive integer keys
SplFixedArray size 4
size 1

Fatal error: Possible integer overflow in memory allocation (2305843009213693953 * 16 + 0) in %s on line 12
Stack trace:
#0 %s(12): SplFixedArray->setSize()
#1 {main}
