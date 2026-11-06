--TEST--
A local userland wrapper serving an include may not open a url wrapper while allow_url_include is off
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
        $this->inner = fopen("u1://" . substr($path, strlen("local://")), $mode);
        return $this->inner !== false;
    }
    function stream_read($n) { return fread($this->inner, $n); }
    function stream_eof() { return feof($this->inner); }
    function stream_stat() { return []; }
    function stream_set_option($o, $a, $b) { return false; }
}
class U {
    public $context;
    private $done = false;
    function stream_open($path, $mode, $options, &$opened) { return true; }
    function stream_read($n) { if ($this->done) return ""; $this->done = true; return "<?php echo 'included\n';"; }
    function stream_eof() { return $this->done; }
    function stream_stat() { return []; }
    function stream_set_option($o, $a, $b) { return false; }
}
stream_wrapper_register("local", "W");
stream_wrapper_register("u1", "U", STREAM_IS_URL);
// an ordinary read through the local wrapper may reach the url one
echo file_get_contents("local://x"), "\n";
// an include through it may not, while allow_url_include is off
var_dump(include "local://x");
?>
--EXPECTF--
<?php echo 'included
';

Warning: fopen(): u1:// wrapper is disabled in the server configuration by allow_url_include=0 in %s on line %d

Warning: fopen(u1://x): Failed to open stream: no suitable wrapper could be found in %s on line %d

Warning: include(local://x): Failed to open stream: "W::stream_open" call failed in %s on line %d

Warning: include(): Failed opening 'local://x' for inclusion (include_path='%s') in %s on line %d
bool(false)
