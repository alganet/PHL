--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
base_convert() carries a number past PHP_INT_MAX as a double and writes the double's digits back
--FILE--
<?php
/* base_convert() reads the number as php does: an int while the next digit
 * keeps it at or below PHP_INT_MAX, a double from that digit on -- and a
 * double is written back by peeling digits off with fmod(), so its low digits
 * are the double's, not the input's. A value too long for a double is
 * infinite, which php refuses. */
foreach ([['7fffffffffffffff', 16, 10], ['8000000000000000', 16, 10], ['ffffffffffffffff', 16, 10], ['ffffffffffffffff', 16, 16],
          ['zzzzzzzzzzzzz', 36, 2], [str_repeat('1', 70), 2, 16], ['18446744073709551616', 10, 36], ['9223372036854775807', 10, 2], [str_repeat('z', 300), 36, 10]] as [$bcvN, $bcvF, $bcvT]) {
    try {
        $bcvR = base_convert($bcvN, $bcvF, $bcvT);
        echo strlen($bcvN), " $bcvF->$bcvT ", $bcvR, "\n";
    } catch (ValueError $e) {
        echo strlen($bcvN), " $bcvF->$bcvT ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
16 16->10 9223372036854775807
16 16->10 9223372036854776028
16 16->10 18446744073709552046
16 16->16 10000000000000000
13 36->2 10010011111101001100000010011111111110100100000000000000000000000000
70 2->16 400000000000000000
20 10->36 3w5e11264sg0g
19 10->2 111111111111111111111111111111111111111111111111111111111111111
300 36->10 An infinite value cannot be converted to base 10
