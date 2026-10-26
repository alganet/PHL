--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An interface refused for its reserved name is refused whole, body included
--FILE--
<?php
interface int { public function f(); const C = 1; }
?>
--EXPECTF--
%AFatal error:%ACannot use "int" as an interface name as it is reserved%A
