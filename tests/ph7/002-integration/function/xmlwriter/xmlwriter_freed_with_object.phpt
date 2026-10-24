--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An XMLWriter's libxml writer goes with the object (and with the writer a second open replaces), so making and dropping writers does not grow memory, and a URI writer's file is finished at unset()
--EXTENSIONS--
xmlwriter
--FILE--
<?php
function flat($fn) {
    for ($i = 0; $i < 300; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 3000; $i++) { $fn(); }
    return memory_get_usage() - $m > 32768 ? 'grows' : 'flat';
}
echo 'object: ', flat(function () { $w = new XMLWriter; $w->openMemory(); $w->startElement('a'); $w->text(str_repeat('x', 100)); $w->endElement(); $w->outputMemory(); }), "\n";
echo 'procedural: ', flat(function () { $w = xmlwriter_open_memory(); xmlwriter_start_element($w, 'a'); }), "\n";
echo 'reopened: ', flat(function () { $w = new XMLWriter; $w->openMemory(); $w->openMemory(); $w->text('a'); }), "\n";
class W extends XMLWriter {}
$w = new W;
$w->openMemory();
$w->writeElement('sub', 'class');
echo $w->outputMemory(), "\n";
$f = __DIR__ . '/xmlwriter_freed_with_object.xml';
$w = new XMLWriter;
$w->openUri($f);
$w->startDocument();
$w->writeElement('done', 'yes');
unset($w);
echo trim(file_get_contents($f)), "\n";
unlink($f);
--EXPECT--
object: flat
procedural: flat
reopened: flat
<sub>class</sub>
<?xml version="1.0"?>
<done>yes</done>
