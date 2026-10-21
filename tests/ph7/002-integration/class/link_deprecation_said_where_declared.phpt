--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A link-time deprecation is said where the class is declared
--INI--
error_reporting=-1
display_errors=1
log_errors=0
--FILE--
<?php
// A class php links where its declaration RUNS -- an anonymous one at its first
// `new`, a top-level one with an interface at its statement -- says its link-time
// deprecations there: a handler installed by then sees them, and `@` around the
// statement holds them back.
echo "start\n";
set_error_handler(function ($no, $str, $file, $line) {
    echo "handler $no line $line: ", strtok($str, ','), "\n";
    return true;
});
function make() {
    return new class implements Countable, Serializable {
        function count() { return 0; }
        function serialize() {}
        function unserialize($d) {}
    };
}
echo "before first new\n";
make();
make();
class Top implements Countable { function count() { return 0; } }
restore_error_handler();
@eval('class Quiet implements Countable { function count() { return 0; } }');
echo "end\n";
--EXPECTF--
start
before first new
handler 8192 line 13: Return type of Countable@anonymous::count() should either be compatible with Countable::count(): int
handler 8192 line 12: Countable@anonymous implements the Serializable interface
handler 8192 line 21: Return type of Top::count() should either be compatible with Countable::count(): int
end
