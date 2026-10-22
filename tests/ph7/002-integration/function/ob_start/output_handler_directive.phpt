--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
output_handler opens a buffer at request startup with the named built-in function as its handler
--DESCRIPTION--
php's request startup opens a buffer whose handler is the function
output_handler names, in preference to output_buffering and with no chunk
size. The handler is called with php's flags, and here str_repeat() uses
them as its count. It runs before any of the script's own code, so only a
built-in function can be named. PHL ignored the directive.
--INI--
output_handler=str_repeat
output_buffering=4096
--FILE--
<?php
echo "[", ob_get_level(), " ", implode(',', ob_list_handlers()), " ", ob_get_status()['chunk_size'], "]";
ob_flush();
echo "|";
?>
--EXPECT--
[1 str_repeat 0][1 str_repeat 0][1 str_repeat 0][1 str_repeat 0][1 str_repeat 0]||||||||
