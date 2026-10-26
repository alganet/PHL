--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reference taken of a first-class callable is a compile fatal
--FILE--
<?php
class Cls { static function sm() {} }
$h = & Cls :: sm ( ... ) ;
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot use result of built-in function in write context %s
