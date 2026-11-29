--TEST--
An fopen() inside a userland stream_open() reports its own url and reason
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class W {
    public $context;
    public $inner;
    function stream_open($path, $mode, $options, &$opened) {
        $target = substr($path, strlen("w1://"));
        $this->inner = fopen($target, $mode);
        return $this->inner !== false;
    }
    function stream_read($n) { return fread($this->inner, $n); }
    function stream_eof() { return feof($this->inner); }
    function stream_stat() { return []; }
}
stream_wrapper_register("w1", "W");
$missing = "phl_no_such_dir_" . getmypid() . "/x";   // relative: no OS's temp dir in the expectation
var_dump(fopen("w1://$missing", "r"));
var_dump(file_get_contents("w1://data:text/plain;bad,x"));
var_dump(file_get_contents("w1://data:,ok"));
?>
--EXPECTF--

Warning: fopen(phl_no_such_dir_%d/x): Failed to open stream: No such file or directory in %s on line %d

Warning: fopen(w1://phl_no_such_dir_%d/x): Failed to open stream: "W::stream_open" call failed in %s on line %d
bool(false)

Warning: fopen(data:text/plain;bad,x): Failed to open stream: rfc2397: illegal parameter in %s on line %d

Warning: file_get_contents(w1://data:text/plain;bad,x): Failed to open stream: "W::stream_open" call failed in %s on line %d
bool(false)
string(2) "ok"
