--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
headers_sent() answers $line before $filename
--FILE--
<?php
// headers_sent() answers $line before $filename
class Peek {
    function __destruct() {
        global $line;
        echo "old filename released, line is ", var_export($line, true), "\n";
    }
}
$file = new Peek;
$line = "unset";
var_dump(headers_sent($file, $line));
var_dump($file, $line);
--EXPECT--
old filename released, line is 0
bool(true)
string(0) ""
int(0)
