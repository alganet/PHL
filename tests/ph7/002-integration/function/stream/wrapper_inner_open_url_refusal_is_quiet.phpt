--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A wrapper's own open of a URL resource that allow_url_fopen turns off fails without its own warning
--INI--
allow_url_fopen=0
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "  warning: $msg\n"; return true; });
var_dump(file_get_contents("php://filter/read=string.rot13/resource=data:text/plain,abc"));
var_dump(file_get_contents("compress.zlib://data:text/plain,abc"));
var_dump(file_get_contents("data:text/plain,abc"));
--EXPECT--
  warning: file_get_contents(php://filter/read=string.rot13/resource=data:text/plain,abc): Failed to open stream: operation failed
bool(false)
  warning: file_get_contents(compress.zlib://data:text/plain,abc): Failed to open stream: operation failed
bool(false)
  warning: file_get_contents(): data:// wrapper is disabled in the server configuration by allow_url_fopen=0
  warning: file_get_contents(data:text/plain,abc): Failed to open stream: no suitable wrapper could be found
bool(false)
