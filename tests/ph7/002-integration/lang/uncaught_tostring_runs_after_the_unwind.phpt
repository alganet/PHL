--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An uncaught report's __toString() runs once the throw has unwound every frame: no function, builtin, eval or include under it
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class E extends Exception {
    public function __toString(): string {
        return 'E sees ' . count(debug_backtrace()) . ' frame(s): ' . debug_backtrace()[0]['function'];
    }
}
$inc = tempnam(sys_get_temp_dir(), 'phl');
file_put_contents($inc, '<?php function thrower() { throw new E("deep"); } thrower();');
register_shutdown_function(function () use ($inc) { unlink($inc); echo "removed\n"; });
function outer($inc) {
    array_map(function () use ($inc) { eval('include $inc;'); }, [1]);
}
outer($inc);
--EXPECTF--

Fatal error: Uncaught E sees 1 frame(s): __toString
  thrown in %s on line 1
removed
