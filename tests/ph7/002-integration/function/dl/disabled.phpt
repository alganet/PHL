--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
dl() with enable_dl off is php's warning and false before anything else is asked of the name
--INI--
enable_dl=0
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "warning: $msg\n"; return true; });
var_dump(dl('anything'), dl('a/b'));
--EXPECT--
warning: dl(): Dynamically loaded extensions aren't enabled
warning: dl(): Dynamically loaded extensions aren't enabled
bool(false)
bool(false)
