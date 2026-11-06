--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
session_start()'s read_and_close is read as an integer and closes for one above zero; a string that is no integer is a TypeError quoting it
--INI--
session.use_cookies=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
$dir = __DIR__ . '/session_start_read_and_close_values.d';
@mkdir($dir);
session_save_path($dir);
foreach ([true, 1, '1', ' 7 ', 777, -1, false, 0, '0', '00000', '-3', 'true', 'no', '1.0', '1e3', '99999999999999999999'] as $v) {
    try {
        session_start(['read_and_close' => $v]);
        echo var_export($v, true), ': ', session_status() === PHP_SESSION_ACTIVE ? 'still active' : 'read and closed', "\n";
        if (session_status() === PHP_SESSION_ACTIVE) {
            session_write_close();
        }
    } catch (TypeError $e) {
        echo var_export($v, true), ': ', $e->getMessage(), "\n";
    }
}
array_map('unlink', glob("$dir/sess_*"));
rmdir($dir);
ob_end_flush();
?>
--EXPECT--
true: read and closed
1: read and closed
'1': read and closed
' 7 ': read and closed
777: read and closed
-1: still active
false: still active
0: still active
'0': still active
'00000': still active
'-3': still active
'true': session_start(): Option "read_and_close" value must be of type compatible with int, "true" given
'no': session_start(): Option "read_and_close" value must be of type compatible with int, "no" given
'1.0': session_start(): Option "read_and_close" value must be of type compatible with int, "1.0" given
'1e3': session_start(): Option "read_and_close" value must be of type compatible with int, "1e3" given
'99999999999999999999': session_start(): Option "read_and_close" value must be of type compatible with int, "99999999999999999999" given
