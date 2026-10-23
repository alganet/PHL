--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Only literals are folded into a braced variable name: a constant, a variable part or a different spelling is an ordinary variable named at run time, and writing it is no $GLOBALS refusal
--FILE--
<?php
const G = "GLOBALS";
${G} = 1;
$s = "ALS";
${"GLOB" . $s} = 2;
${"glob" . "als"} = 3;
${"GLOB" . "ALS" . "X"} = 4;
${"GLOB" . "ALS"}["k"] = 5;
var_dump(is_array($GLOBALS), $globals, $GLOBALSX, $k);
--EXPECT--
bool(true)
int(3)
int(4)
int(5)
