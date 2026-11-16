--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fclose() refuses the stream an XMLWriter's openUri() owns
--INI--
display_errors=1
log_errors=0
--FILE--
<?php
// An XMLWriter owns the stream openUri() opened: fclose() of the resource
// get_resources() lists refuses with php's warning, and the writer writes on.
$f = sys_get_temp_dir() . '/phl_xw_' . getmypid() . '.xml';
$w = new XMLWriter();
$w->openUri($f);
$w->startElement('a');
$res = get_resources();
var_dump(fclose(end($res)));
$w->text('x');
$w->endElement();
$w->flush();
unset($w);
var_dump(file_get_contents($f));
@unlink($f);
// a writer over the script's own stream does not own it
$h = fopen('php://memory', 'w+');
$v = new XMLWriter();
$v->openUri('php://memory');
var_dump(fclose($h));
--EXPECTF--

Warning: fclose(): cannot close the provided stream, as it must not be manually closed in %s on line 9
bool(false)
string(8) "<a>x</a>"
bool(true)
