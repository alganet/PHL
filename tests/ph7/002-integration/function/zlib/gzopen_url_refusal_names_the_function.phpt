--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
gzopen(), gzfile() and readgzfile() name themselves when allow_url_fopen refuses the URL they open
--INI--
allow_url_fopen=0
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "  warning: $msg\n"; return true; });
var_dump(gzopen("data:text/plain,abc", "r") !== false);
var_dump(gzfile("data:text/plain,abc"));
var_dump(readgzfile("data:text/plain,abc"));
--EXPECT--
  warning: gzopen(): data:// wrapper is disabled in the server configuration by allow_url_fopen=0
  warning: gzopen(data:text/plain,abc): Failed to open stream: no suitable wrapper could be found
bool(false)
  warning: gzfile(): data:// wrapper is disabled in the server configuration by allow_url_fopen=0
  warning: gzfile(data:text/plain,abc): Failed to open stream: no suitable wrapper could be found
bool(false)
  warning: readgzfile(): data:// wrapper is disabled in the server configuration by allow_url_fopen=0
  warning: readgzfile(data:text/plain,abc): Failed to open stream: no suitable wrapper could be found
bool(false)
