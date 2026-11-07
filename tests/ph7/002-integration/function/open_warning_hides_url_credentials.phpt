--TEST--
A failed open's warnings show a url's credentials as dots, as php_strip_url_passwd() does
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
set_include_path('.');
set_error_handler(function ($n, $m) { echo "W: $m\n"; return true; });
class refusing_wrapper {
    public $context;
    function stream_open($path, $mode, $options, &$opened) { return false; }
}
stream_wrapper_register('uw', 'refusing_wrapper');
foreach (['uw://user:secret@host/x', 'uw://a@host/', 'uw://@host/', 'uw://host/p@th/x', 'uw://host/no-credentials', '/nonexistent/u:p@x'] as $u) {
    var_dump(file_get_contents($u));
}
var_dump(fopen('uw://user:secret@host/x', 'r'));
var_dump(include 'uw://user:secret@host/x.php');
try {
    require 'uw://user:secret@host/x.php';
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
--EXPECT--
W: file_get_contents(uw://...@host/x): Failed to open stream: "refusing_wrapper::stream_open" call failed
bool(false)
W: file_get_contents(uw://.@host/): Failed to open stream: "refusing_wrapper::stream_open" call failed
bool(false)
W: file_get_contents(uw://@host/): Failed to open stream: "refusing_wrapper::stream_open" call failed
bool(false)
W: file_get_contents(uw://...@th/x): Failed to open stream: "refusing_wrapper::stream_open" call failed
bool(false)
W: file_get_contents(uw://host/no-credentials): Failed to open stream: "refusing_wrapper::stream_open" call failed
bool(false)
W: file_get_contents(/nonexistent/u:p@x): Failed to open stream: No such file or directory
bool(false)
W: fopen(uw://...@host/x): Failed to open stream: "refusing_wrapper::stream_open" call failed
bool(false)
W: include(uw://...@host/x.php): Failed to open stream: "refusing_wrapper::stream_open" call failed
W: include(): Failed opening 'uw://...@host/x.php' for inclusion (include_path='.')
bool(false)
W: require(uw://...@host/x.php): Failed to open stream: "refusing_wrapper::stream_open" call failed
Failed opening required 'uw://...@host/x.php' (include_path='.')
