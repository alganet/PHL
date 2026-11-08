--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_check_encoding() refuses an array that contains itself instead of recursing forever
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$c = ['z']; $c[] = &$c; var_dump(mb_check_encoding($c, 'UTF-8'));
$d = ['a', ['b', ['c']], 'k'=>"\xff"]; var_dump(mb_check_encoding($d, 'UTF-8'));
$e = ['a', ['b', ['c']]]; var_dump(mb_check_encoding($e, 'UTF-8'));
$x = ['q']; $f = [$x, $x]; var_dump(mb_check_encoding($f, 'UTF-8'));
$g = ['a']; $g['r'] = &$g; $g['s'] = "\xff"; var_dump(mb_check_encoding($g, 'UTF-8'));
echo "done\n";
--EXPECTF--

Warning: mb_check_encoding(): Cannot not handle circular references in %s on line 2
bool(false)
bool(false)
bool(true)
bool(true)

Warning: mb_check_encoding(): Cannot not handle circular references in %s on line 6
bool(false)
done
