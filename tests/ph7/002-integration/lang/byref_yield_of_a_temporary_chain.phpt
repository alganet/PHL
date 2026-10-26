--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference generator yielding an access chain on a temporary is a compile fatal
--FILE--
<?php
function &g() { yield C[3]; }
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot use temporary expression in write context %s
