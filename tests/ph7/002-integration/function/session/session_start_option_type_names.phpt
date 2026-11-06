--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
session_start()'s option TypeError names an object by its class and refuses a float even when it is integral, as php does
--INI--
session.use_cookies=0
session.save_path=
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
foreach ([new stdClass, new ArrayObject([]), [1], null, 1.5, 1.0] as $v) {
    try {
        session_start(['option' => $v]);
        echo "started\n";
        session_abort();
    } catch (TypeError $e) {
        echo $e->getMessage(), "\n";
    }
}
ob_end_flush();
?>
--EXPECT--
session_start(): Option "option" must be of type string|int|bool, stdClass given
session_start(): Option "option" must be of type string|int|bool, ArrayObject given
session_start(): Option "option" must be of type string|int|bool, array given
session_start(): Option "option" must be of type string|int|bool, null given
session_start(): Option "option" must be of type string|int|bool, float given
session_start(): Option "option" must be of type string|int|bool, float given
