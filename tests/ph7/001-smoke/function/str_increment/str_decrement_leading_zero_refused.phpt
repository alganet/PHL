--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
str_decrement() refuses every string that starts with '0', not only the ones it cannot borrow from
--FILE--
<?php
/* str_decrement() refuses any string that starts with '0' -- "0x1" and "01"
 * as much as "0" -- before it decrements anything; a decrement that LEAVES a
 * leading '0' drops it, and one that borrows past the first character
 * shortens the string. */
foreach (['0x1', '01', '0a', '0', '00', '10', '1a', 'a0', 'A0', 'aa', 'Ba', 'b', 'a', 'z9', '100'] as $sdcS) {
    try {
        $sdcR = str_decrement($sdcS);
        echo json_encode($sdcS), ' => ', json_encode($sdcR), "\n";
    } catch (ValueError $e) {
        echo json_encode($sdcS), ' => ', $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"0x1" => str_decrement(): Argument #1 ($string) "0x1" is out of decrement range
"01" => str_decrement(): Argument #1 ($string) "01" is out of decrement range
"0a" => str_decrement(): Argument #1 ($string) "0a" is out of decrement range
"0" => str_decrement(): Argument #1 ($string) "0" is out of decrement range
"00" => str_decrement(): Argument #1 ($string) "00" is out of decrement range
"10" => "9"
"1a" => "z"
"a0" => "9"
"A0" => "9"
"aa" => "z"
"Ba" => "Az"
"b" => "a"
"a" => str_decrement(): Argument #1 ($string) "a" is out of decrement range
"z9" => "z8"
"100" => "99"
