--TEST--
error_get_last() carries the trace a fatal printed, until the next error
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=0
log_errors=0
fatal_error_backtraces=1
zend.exception_ignore_args=1
--FILE--
<?php
register_shutdown_function(function () {
    $e = error_get_last();
    echo "type ", $e['type'], ", keys ", implode(',', array_keys($e)), "\n";
    foreach ($e['trace'] ?? [] as $i => $f) {
        echo "#$i ", $f['function'], " line ", $f['line'], isset($f['args']) ? " with args" : "", "\n";
    }
    error_clear_last();
    var_dump(error_get_last());
    @trigger_error("later", E_USER_WARNING);
    var_dump(array_keys(error_get_last()));
});
function declare_twice() {
    eval("class Foo {} class Foo {}");
}
declare_twice();
?>
--EXPECTF--
type 64, keys type,message,file,line,trace
#0 eval line 14
#1 declare_twice line 16
NULL
array(4) {
  [0]=>
  string(4) "type"
  [1]=>
  string(7) "message"
  [2]=>
  string(4) "file"
  [3]=>
  string(4) "line"
}
