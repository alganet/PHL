--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter default holding an anonymous class is a compile fatal
--FILE--
<?php
function f($a = new class(1) extends stdClass {}) {}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot use anonymous class in constant expression %s
