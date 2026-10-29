--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure with attributes is a statement of a control structure's unbraced body
--FILE--
<?php
if (1) #[A] fn() => 1;
if (1) #[A] static fn() => 2;
if (0) ; else #[A] function () {};
foreach ([1] as $v) #[A] fn() => $v;
echo "ran\n";
--EXPECT--
ran
