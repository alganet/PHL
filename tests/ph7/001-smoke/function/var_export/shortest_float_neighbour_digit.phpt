--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
a float's shortest round-trip form may end one unit off its correctly rounded digits, and var_dump/var_export/json_encode/serialize print it
--FILE--
<?php
/* The shortest decimal that round-trips is not always the correctly rounded
 * one: next to a power of two the rounding interval below is half the one
 * above, and the shortest string inside it can be the neighbour one unit away
 * in the last digit. var_dump, var_export, json_encode and serialize all
 * print that shortest form. */
foreach (['0060000000000000', '0100000000000000', '0420000000000000', '0660000000000000', '0d70000000000000', '2800000000000000', '3ff0000000000000', '4330000000000000'] as $srnB) {
    $srnD = unpack('E', hex2bin($srnB))[1];
    ob_start(); var_dump($srnD); $srnV = trim(ob_get_clean());
    $srnBack = bin2hex(pack('E', (float)var_export($srnD, true)));
    echo $srnB, ' ', $srnV, ' ', var_export($srnD, true), ' ', json_encode($srnD), ' ', serialize($srnD), ' ', $srnBack === $srnB ? 'round-trips' : 'LOST', "\n";
}
?>
--EXPECT--
0060000000000000 float(7.120236347223045E-307) 7.120236347223045E-307 7.120236347223045e-307 d:7.120236347223045E-307; round-trips
0100000000000000 float(7.291122019556398E-304) 7.291122019556398E-304 7.291122019556398e-304 d:7.291122019556398E-304; round-trips
0420000000000000 float(8.209073602596753E-289) 8.209073602596753E-289 8.209073602596753e-289 d:8.209073602596753E-289; round-trips
0660000000000000 float(5.641232424577593E-278) 5.641232424577593E-278 5.641232424577593e-278 d:5.641232424577593E-278; round-trips
0d70000000000000 float(5.858190679279809E-244) 5.858190679279809E-244 5.858190679279809e-244 d:5.858190679279809E-244; round-trips
2800000000000000 float(5.075883674631299E-116) 5.075883674631299E-116 5.075883674631299e-116 d:5.075883674631299E-116; round-trips
3ff0000000000000 float(1) 1.0 1 d:1; round-trips
4330000000000000 float(4503599627370496) 4503599627370496.0 4503599627370496 d:4503599627370496; round-trips
