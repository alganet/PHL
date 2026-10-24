--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty const initializer is a parse error
--FILE--
<?php
const A = ;
echo "unreachable\n";
?>
--EXPECTF--
%Asyntax error, unexpected token ";"%A
--CLEAN--
<?php
