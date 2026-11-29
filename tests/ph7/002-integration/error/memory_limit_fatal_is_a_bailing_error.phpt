--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The memory_limit fatal is a bailing E_ERROR with php's trace
--INI--
memory_limit=16M
--FILE--
<?php
// The memory_limit fatal is php's bailing E_ERROR: the trace starts at the builtin
// whose allocation crossed the ceiling, and the shutdown functions still run with
// it as the last error. (Only the trace's first frame is pinned: php 8.5.13's
// delayed out-of-memory handling reports the internal call alone, `#0 ...
// str_repeat()` then `#1 {main}`, where 8.5.12 also listed grow().)
register_shutdown_function(function () {
    $e = error_get_last();
    echo "shutdown: ", $e['type'], " ", strtok($e['message'], '('), "\n";
});
function grow() { return str_repeat('x', 64 * 1024 * 1024); }
$s = grow();
echo "unreachable\n";
--EXPECTF--
PHP Fatal error:  Allowed memory size of %d bytes exhausted (tried to allocate %d bytes) in %s on line 11
Stack trace:
#0 %s(11): str_repeat()
%A{main}
shutdown: 1 Allowed memory size of %d bytes exhausted 
