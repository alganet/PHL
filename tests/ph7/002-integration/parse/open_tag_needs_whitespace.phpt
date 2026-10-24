--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
<?php is the open tag only before whitespace or the end of input: <?phpX is the short tag <? and a name
--INI--
short_open_tag=1
--FILE--
a<?php	echo 1; ?>b<?PHP
echo 2; ?>c<? echo 3; ?>d<?phpecho 4; ?>e
--EXPECTF--
%AParse error:%Asyntax error, unexpected integer "4" in %s on line 2%A
