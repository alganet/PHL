--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A handler throwing on an include's open warning ends the construct there
--FILE--
<?php
set_error_handler(function ($no, $msg) {
    echo "handler: ", explode('(', $msg)[0], "\n";
    throw new RuntimeException('from the handler');
});
foreach (['include', 'include_once', 'require', 'require_once'] as $how) {
    try {
        match ($how) {
            'include'      => include 'no-such-file.inc',
            'include_once' => include_once 'no-such-file.inc',
            'require'      => require 'no-such-file.inc',
            'require_once' => require_once 'no-such-file.inc',
        };
        echo "not reached\n";
    } catch (Throwable $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
handler: include
RuntimeException: from the handler
handler: include_once
RuntimeException: from the handler
handler: require
RuntimeException: from the handler
handler: require_once
RuntimeException: from the handler
