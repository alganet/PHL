--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A needle that is only a byte-order mark decodes to the empty needle in the mb search functions
--FILE--
<?php
foreach (['UCS-2', 'UTF-16', 'UTF-16LE', 'UCS-4', 'UTF-32'] as $e) {
    $w = str_contains($e, '4') || str_contains($e, '32') ? 4 : 2;
    $be = $w == 2 ? "\xFE\xFF" : "\0\0\xFE\xFF"; $le = $w == 2 ? "\xFF\xFE" : "\xFF\xFE\0\0";
    $h = mb_convert_encoding('abc', $e, 'UTF-8');
    $r = [];
    foreach ([$be, $le, $be . mb_convert_encoding('b', $e, 'UTF-8')] as $n) {
        foreach (['mb_strpos', 'mb_strrpos', 'mb_stripos', 'mb_substr_count'] as $f) {
            try { $r[] = var_export($f($h, $n, ...($f == 'mb_substr_count' ? [$e] : [0, $e])), true); }
            catch (ValueError $x) { $r[] = 'VE'; }
        }
    }
    echo "$e: ", implode(' ', $r), "\n";
}
--EXPECT--
UCS-2: 0 3 0 VE 0 3 0 VE 1 1 1 1
UTF-16: 0 3 0 VE 0 3 0 VE 1 1 1 1
UTF-16LE: false false false 0 false false false 0 false false false 0
UCS-4: 0 3 0 VE 0 3 0 VE 1 1 1 1
UTF-32: 0 3 0 VE 0 3 0 VE 1 1 1 1
