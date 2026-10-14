--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
precision from php.ini holds from the first conversion
--INI--
precision=6
--FILE--
<?php
$v = 2/3;
echo $v, ' ', ini_get('precision'), "\n";
ini_restore('precision');
echo $v, "\n";
?>
--EXPECT--
0.666667 6
0.666667
