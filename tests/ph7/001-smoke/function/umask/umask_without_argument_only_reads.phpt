--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
umask() with no argument, or null, reads the mask and leaves it as it was
--FILE--
<?php
$umt_old = umask();
var_dump(umask() === $umt_old, umask(null) === $umt_old, umask() === $umt_old);
// umask(077) answers the old mask; what it set (0 on Windows, whose CRT keeps
// only the owner's write bit) is then only read, however often it is asked
var_dump(umask(077) === $umt_old);
$umt_set = umask();
var_dump(umask() === $umt_set, umask(null) === $umt_set, umask() === $umt_set);
umask($umt_old);
var_dump(umask() === $umt_old);
--EXPECT--
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
