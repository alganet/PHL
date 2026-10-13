--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
?mixed is refused: mixed already includes null
--DESCRIPTION--
php: "Type mixed cannot be marked as nullable since mixed already includes
null", whatever case the keyword is written in.
--FILE--
<?php
echo "unreached\n";
function f(?Mixed $x) {}
?>
--EXPECTF--
%AType mixed cannot be marked as nullable since mixed already includes null in %s on line 3%A
