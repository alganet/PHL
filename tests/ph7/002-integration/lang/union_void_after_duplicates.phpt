--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
void and never in a union are refused only after php duplicate checks
--DESCRIPTION--
php reads the whole type before it refuses `void` or `never` beside another
type, so a duplicate anywhere in the list is the refusal it prints.
--FILE--
<?php
echo "unreached\n";
function f(): void|int|int {}
?>
--EXPECTF--
%ADuplicate type int is redundant in %s on line 3%A
