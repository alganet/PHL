--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An uncaught anonymous-class modifier CompileError prints as one Fatal error line, before a later parse error
--FILE--
<?php
echo "never\n";
$o = new
    final class {};
$y = ;
?>
--EXPECTF--
%AFatal error:%ACannot use the final modifier on an anonymous class in %s on line 4
