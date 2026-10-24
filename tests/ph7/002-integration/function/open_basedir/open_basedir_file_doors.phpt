--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
open_basedir refuses every plain-file door outside its list with php's warning -- and a stream open adds its own failure, glob() filters, realpath() judges what the name resolved to
--FILE--
<?php
$D = __DIR__ . '/open_basedir_doors.d';
@mkdir($D); @mkdir("$D/in"); @mkdir("$D/out");
file_put_contents("$D/out/f", "secret\n");
file_put_contents("$D/in/g", "mine\n");
$N = str_replace('\\', '/', $D);
set_error_handler(function ($n, $s) use ($N) {
    $s = preg_replace("/\\(include_path='[^']*'\\)/", "(include_path=...)", $s);
    echo "  W: ", str_replace($N, 'D', str_replace('\\', '/', $s)), "\n";
    return true;
});
var_dump(ini_set('open_basedir', "$D/in") !== false);
$o = "$D/out/f";
$od = "$D/out";
$calls = [
    'fopen' => fn() => fopen($o, 'r'),
    'fopen file://' => fn() => fopen("file://$o", 'r'),
    'file_get_contents' => fn() => file_get_contents($o),
    'file_put_contents' => fn() => file_put_contents("$od/new", 'x'),
    'file' => fn() => file($o),
    'readfile' => fn() => readfile($o),
    'php://filter' => fn() => file_get_contents("php://filter/resource=$o"),
    'copy from' => fn() => copy($o, "$D/in/c"),
    'copy to' => fn() => copy("$D/in/g", "$od/c"),
    'rename from' => fn() => rename($o, "$D/in/r"),
    'rename to' => fn() => rename("$D/in/g", "$od/r"),
    'unlink' => fn() => unlink($o),
    'touch' => fn() => touch($o),
    'chmod' => fn() => chmod($o, 0644),
    'mkdir' => fn() => mkdir("$od/d"),
    'rmdir' => fn() => rmdir("$od/d"),
    'opendir' => fn() => opendir($od),
    'scandir' => fn() => scandir($od),
    'glob' => fn() => glob("$od/*"),
    'is_file' => fn() => is_file($o),
    'is_dir' => fn() => is_dir($od),
    'file_exists' => fn() => file_exists($o),
    'is_readable' => fn() => is_readable($o),
    'is_writable' => fn() => is_writable($o),
    'filesize' => fn() => filesize($o),
    'filemtime' => fn() => filemtime($o),
    'stat' => fn() => stat($o),
    'realpath' => fn() => realpath($o),
    'realpath missing' => fn() => realpath("$od/nope"),
    'tempnam' => fn() => tempnam($od, 'x'),
    'disk_free_space' => fn() => disk_free_space($od),
    'chdir' => fn() => chdir($od),
    'parse_ini_file' => fn() => parse_ini_file($o),
    'md5_file' => fn() => md5_file($o),
    'hash_file' => fn() => hash_file('crc32b', $o),
    'highlight_file' => fn() => highlight_file($o, true),
    'include' => fn() => include $o,
    'error_log to file' => fn() => error_log("x\n", 3, "$od/log"),
    'ini_set error_log' => fn() => ini_set('error_log', "$od/log"),
    'inside: write' => fn() => file_put_contents("$D/in/h", "ok"),
    'inside: read' => fn() => file_get_contents("$D/in/h"),
    'inside: not yet there' => fn() => file_exists("$D/in/a/b/c"),
    'inside: glob' => fn() => count(glob("$D/in/*")),
    'inside: dir itself' => fn() => is_dir("$D/in"),
    'dot-dot out' => fn() => file_exists("$D/in/../out/f"),
];
foreach ($calls as $name => $f) {
    echo "$name:\n";
    $r = $f();
    echo "  = ", is_resource($r) ? 'resource' : (is_array($r) ? 'array' : var_export($r, true)), "\n";
}
--CLEAN--
<?php
$D = __DIR__ . "/open_basedir_doors.d";
$w = function ($p) use (&$w) { if (is_dir($p) && !is_link($p)) { foreach (scandir($p) as $e) { if ($e !== "." && $e !== "..") { $w("$p/$e"); } } rmdir($p); } elseif (file_exists($p) || is_link($p)) { unlink($p); } };
$w($D);
--EXPECT--
bool(true)
fopen:
  W: fopen(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  W: fopen(D/out/f): Failed to open stream: Operation not permitted
  = false
fopen file://:
  W: fopen(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  W: fopen(file://D/out/f): Failed to open stream: Operation not permitted
  = false
file_get_contents:
  W: file_get_contents(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  W: file_get_contents(D/out/f): Failed to open stream: Operation not permitted
  = false
file_put_contents:
  W: file_put_contents(): open_basedir restriction in effect. File(D/out/new) is not within the allowed path(s): (D/in)
  W: file_put_contents(D/out/new): Failed to open stream: Operation not permitted
  = false
file:
  W: file(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  W: file(D/out/f): Failed to open stream: Operation not permitted
  = false
readfile:
  W: readfile(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  W: readfile(D/out/f): Failed to open stream: Operation not permitted
  = false
php://filter:
  W: file_get_contents(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  W: file_get_contents(php://filter/resource=D/out/f): Failed to open stream: operation failed
  = false
copy from:
  W: copy(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  = false
copy to:
  W: copy(): open_basedir restriction in effect. File(D/out/c) is not within the allowed path(s): (D/in)
  W: copy(D/out/c): Failed to open stream: Operation not permitted
  = false
rename from:
  W: rename(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  = false
rename to:
  W: rename(): open_basedir restriction in effect. File(D/out/r) is not within the allowed path(s): (D/in)
  = false
unlink:
  W: unlink(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  = false
touch:
  W: touch(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  = false
chmod:
  W: chmod(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  = false
mkdir:
  W: mkdir(): open_basedir restriction in effect. File(D/out/d) is not within the allowed path(s): (D/in)
  = false
rmdir:
  W: rmdir(): open_basedir restriction in effect. File(D/out/d) is not within the allowed path(s): (D/in)
  = false
opendir:
  W: opendir(): open_basedir restriction in effect. File(D/out) is not within the allowed path(s): (D/in)
  W: opendir(D/out): Failed to open directory: Operation not permitted
  = false
scandir:
  W: scandir(): open_basedir restriction in effect. File(D/out) is not within the allowed path(s): (D/in)
  W: scandir(D/out): Failed to open directory: Operation not permitted
  W: scandir(): (errno 1): Operation not permitted
  = false
glob:
  = false
is_file:
  W: is_file(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  = false
is_dir:
  W: is_dir(): open_basedir restriction in effect. File(D/out) is not within the allowed path(s): (D/in)
  = false
file_exists:
  W: file_exists(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  = false
is_readable:
  W: is_readable(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  = false
is_writable:
  W: is_writable(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  = false
filesize:
  W: filesize(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  = false
filemtime:
  W: filemtime(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  = false
stat:
  W: stat(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  = false
realpath:
  W: realpath(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  = false
realpath missing:
  = false
tempnam:
  W: tempnam(): open_basedir restriction in effect. File(D/out) is not within the allowed path(s): (D/in)
  = false
disk_free_space:
  W: disk_free_space(): open_basedir restriction in effect. File(D/out) is not within the allowed path(s): (D/in)
  = false
chdir:
  W: chdir(): open_basedir restriction in effect. File(D/out) is not within the allowed path(s): (D/in)
  = false
parse_ini_file:
  W: parse_ini_file(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  W: parse_ini_file(D/out/f): Failed to open stream: Operation not permitted
  = false
md5_file:
  W: md5_file(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  W: md5_file(D/out/f): Failed to open stream: Operation not permitted
  = false
hash_file:
  W: hash_file(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  W: hash_file(D/out/f): Failed to open stream: Operation not permitted
  = false
highlight_file:
  W: highlight_file(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  = false
include:
  W: include(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in)
  W: include(D/out/f): Failed to open stream: Operation not permitted
  W: include(): Failed opening 'D/out/f' for inclusion (include_path=...)
  = false
error_log to file:
  W: error_log(): open_basedir restriction in effect. File(D/out/log) is not within the allowed path(s): (D/in)
  W: error_log(D/out/log): Failed to open stream: Operation not permitted
  = false
ini_set error_log:
  W: ini_set(): open_basedir restriction in effect. File(D/out/log) is not within the allowed path(s): (D/in)
  = false
inside: write:
  = 2
inside: read:
  = 'ok'
inside: not yet there:
  = false
inside: glob:
  = 2
inside: dir itself:
  = true
dot-dot out:
  W: file_exists(): open_basedir restriction in effect. File(D/in/../out/f) is not within the allowed path(s): (D/in)
  = false
