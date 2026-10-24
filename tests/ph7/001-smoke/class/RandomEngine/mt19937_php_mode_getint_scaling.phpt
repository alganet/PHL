--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Randomizer::getInt() on an Mt19937 engine in MT_RAND_PHP mode keeps php's legacy one-draw scaling
--FILE--
<?php
/* A Random\Engine\Mt19937 in the deprecated MT_RAND_PHP mode keeps mt_rand()'s
 * old scaling for Randomizer::getInt() -- one draw, its top 31 bits, scaled in
 * double space -- and its constructor raises php's deprecation. */
set_error_handler(function ($n, $s) { echo "deprecated: $s\n"; return true; }, E_DEPRECATED);
$rlgE = new Random\Engine\Mt19937(42, MT_RAND_PHP);
restore_error_handler();
$rlgR = new Random\Randomizer($rlgE);
echo json_encode([$rlgR->getInt(1, 100), $rlgR->getInt(-10, 10), $rlgR->getInt(0, PHP_INT_MAX), $rlgR->getInt(PHP_INT_MIN, PHP_INT_MAX)]), "\n";
echo bin2hex($rlgR->getBytes(6)), ' ', json_encode($rlgR->shuffleArray([1, 2, 3, 4, 5])), "\n";
?>
--EXPECT--
deprecated: Constant MT_RAND_PHP is deprecated since 8.3, as it uses a biased non-standard variant of Mt19937
deprecated: The MT_RAND_PHP variant of Mt19937 is deprecated
[64,6,8768791796303003648,5792332679391215616]
861ef445ab3e [4,3,2,5,1]
