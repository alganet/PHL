--CREDITS--
SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Unexpected token
--DESCRIPTION--
A binary operator with no left operand is the token php names: the "*" it
could not start an operand with, not the ";" the expression runs into.
--FILE--
<?php
echo 1 + * 2;
?>
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "*"%A
--CLEAN--
<?php

