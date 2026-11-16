--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7's own constants are gone: const declares their names
--FILE--
<?php
// PH7 declared them; a const declaration of one compiles, and lowercase stdin is not a constant.
const MAXINT = 1, UTF8 = 'utf8';
var_dump(MAXINT, UTF8);
try { echo stdin; } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
--EXPECT--
int(1)
string(4) "utf8"
Error: Undefined constant "stdin"
