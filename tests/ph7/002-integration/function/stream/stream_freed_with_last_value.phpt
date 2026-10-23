--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stream is freed with its last value, whatever closed it, so opening streams in a loop does not grow memory; resource numbers keep climbing, a copy of a closed handle still reads closed, the last opened directory is held, and a writer's target survives
--EXTENSIONS--
xmlwriter
--FILE--
<?php
/* A stream goes with its last value: opening and closing streams in a loop
 * does not grow memory, whatever closed them. */
$tmp = tempnam(sys_get_temp_dir(), 'phlstf');
file_put_contents($tmp, "a\nb\n");
function flat($fn) {
    for ($i = 0; $i < 1000; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 10000; $i++) { $fn(); }
    return memory_get_usage() - $m > 16384 ? 'grows' : 'flat';
}
echo 'fopen+fclose: ', flat(function () use ($tmp) { $h = fopen($tmp, 'r'); fclose($h); }), "\n";
echo 'fopen dropped: ', flat(function () use ($tmp) { $h = fopen($tmp, 'r'); }), "\n";
echo 'php://memory: ', flat(function () { $h = fopen('php://memory', 'w+'); fwrite($h, 'x'); fclose($h); }), "\n";
echo 'php://temp: ', flat(function () { $h = fopen('php://temp', 'w+'); fclose($h); }), "\n";
echo 'opendir+closedir: ', flat(function () { $d = opendir('.'); closedir($d); }), "\n";
echo 'opendir dropped: ', flat(function () { $d = opendir('.'); }), "\n";
echo 'with a context: ', flat(function () use ($tmp) { $h = fopen($tmp, 'r', false, stream_context_create(['http' => ['timeout' => 1]])); fclose($h); }), "\n";
echo 'copied, then closed: ', flat(function () use ($tmp) { $h = fopen($tmp, 'r'); $a = [$h, $h]; fclose($h); unset($a); }), "\n";

/* resource numbers keep climbing: a freed handle's number is not handed out again */
$a = fopen($tmp, 'r'); $ia = (int) $a; fclose($a); unset($a);
$b = fopen($tmp, 'r'); var_dump((int) $b > $ia); fclose($b);

/* a closed handle a copy still names reads as closed */
$h = fopen($tmp, 'r'); $copy = $h; fclose($h); unset($h);
var_dump(gettype($copy), is_resource($copy));
unset($copy);

/* the last opened directory is held: readdir() with no argument still works */
$d = opendir(sys_get_temp_dir()); unset($d);
var_dump(is_string(@readdir()));
@closedir();
try { @readdir(); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }

/* a writer keeps the stream it writes to */
$h = fopen('php://memory', 'w+');
$w = XMLWriter::toStream($h);
$keep = $h; unset($h);
$w->startElement('a'); $w->endElement(); $w->flush();
rewind($keep); var_dump(stream_get_contents($keep));
/* ...even when the script kept no copy, and letting the writer go leaves the
 * script's own copy open */
$w = XMLWriter::toStream(fopen('php://memory', 'w+'));
$w->startElement('b'); $w->endElement();
var_dump($w->flush());
$h = fopen('php://memory', 'w+'); $w = XMLWriter::toStream($h); unset($w);
var_dump(is_resource($h)); fclose($h);
unlink($tmp);
--EXPECT--
fopen+fclose: flat
fopen dropped: flat
php://memory: flat
php://temp: flat
opendir+closedir: flat
opendir dropped: flat
with a context: flat
copied, then closed: flat
bool(true)
string(17) "resource (closed)"
bool(false)
bool(true)
No resource supplied
string(4) "<a/>"
int(4)
bool(true)
