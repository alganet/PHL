--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
header_register_callback() runs just before the first output, while a header() can still go out
--FILE--
<?php
// The callback runs just before the first output goes out: the headers are
// not sent yet inside it, so a header() there is kept, and the place output
// began is the statement that triggered it.
header_register_callback(function () {
    $sent = headers_sent($file, $line);
    header('X-From-Callback: 1');
    echo "in callback: sent=", var_export($sent, true), " file=", var_export($file, true), " line=$line\n";
});
echo "first output\n";
var_dump(headers_sent($file, $line), $line);
--EXPECT--
in callback: sent=false file='' line=0
first output
bool(true)
int(10)
