--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The <?= tag echoes its expression and the block goes on after it
--FILE--
a<?=1?>b<?= "x" ?>c<?=
2?>d<?=3;echo 4?>e
--EXPECT--
a1bxc2d34e
