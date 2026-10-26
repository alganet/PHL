--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute named self, parent or static is not resolved against the namespace
--FILE--
<?php
namespace N;
#[Static, static, Self, PARENT, Other, \Abs]
function h() {}
foreach ((new \ReflectionFunction('N\h'))->getAttributes() as $a) {
    echo $a->getName(), "\n";
}
--EXPECT--
static
static
Self
PARENT
N\Other
Abs
