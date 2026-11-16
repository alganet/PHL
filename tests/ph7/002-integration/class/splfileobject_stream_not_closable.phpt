--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fclose() refuses the stream an SplFileObject owns
--INI--
display_errors=1
log_errors=0
--FILE--
<?php
// An SplFileObject owns its stream: fclose() of the resource get_resources()
// lists refuses with php's warning, and the object reads on.
$obj = new SplFileObject(__FILE__);
$resources = get_resources();
var_dump(fclose(end($resources)));
var_dump($obj->fgets());
// an ordinary fopen() handle still closes
$h = fopen(__FILE__, 'r');
var_dump(fclose($h));
--EXPECTF--

Warning: fclose(): cannot close the provided stream, as it must not be manually closed in %s on line 6
bool(false)
string(6) "<?php
"
bool(true)
