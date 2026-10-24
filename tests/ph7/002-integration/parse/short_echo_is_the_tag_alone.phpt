--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Only the <?= tag makes a leading = an echo: after <?php it is a parse error
--FILE--
a<?= 1 ?>b<?php
= 2;
?>c
--EXPECTF--
%AParse error:%Asyntax error, unexpected token "="%Ain %s on line 2%A
