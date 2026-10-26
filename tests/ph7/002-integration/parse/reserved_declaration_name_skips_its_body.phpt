--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A declaration refused for its reserved name is refused whole, body included
--FILE--
<?php
class int { const C = 1; public function f() {} }
?>
--EXPECTF--
%AFatal error:%ACannot use "int" as a class name as it is reserved%A
