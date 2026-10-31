--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A userland wrapper method is called by the internal function, or at an include line
--FILE--
<?php
class W {
    public $context;
    static $t = '';
    function stream_open($p, $m, $o, &$op) { if (W::$t === 'stream_open') throw new Exception('o'); return true; }
    function stream_write($d) { if (W::$t === 'stream_write') throw new Exception('w'); return strlen($d); }
    function stream_close() { if (W::$t === 'stream_close') throw new Exception('c'); }
    function url_stat($p, $f) { if (W::$t === 'url_stat') throw new Exception('u'); return false; }
    function unlink($p) { if (W::$t === 'unlink') throw new Exception('un'); return true; }
    function rename($a, $b) { if (W::$t === 'rename') throw new Exception('rn'); return true; }
    function mkdir($p, $m, $o) { if (W::$t === 'mkdir') throw new Exception('mk'); return true; }
    function stream_metadata($p, $o, $v) { if (W::$t === 'stream_metadata') throw new Exception('md'); return true; }
    function dir_opendir($p, $o) { if (W::$t === 'dir_opendir') throw new Exception('do'); return true; }
    function dir_closedir() { return true; }
}
class V { public $context; function url_stat($p, $f, $x) { return false; } }
set_error_handler(fn() => true);
stream_wrapper_register('sw', 'W');
stream_wrapper_register('sv', 'V');
$tests = [
    'stream_open' => fn() => fopen('sw://a', 'r'),
    'stream_write' => function () { $f = fopen('sw://a', 'w'); fwrite($f, 'x'); },
    'stream_close' => function () { $f = fopen('sw://a', 'r'); fclose($f); },
    'url_stat' => fn() => file_exists('sw://a'),
    'unlink' => fn() => unlink('sw://a'),
    'rename' => fn() => rename('sw://a', 'sw://b'),
    'mkdir' => fn() => mkdir('sw://a'),
    'stream_metadata' => fn() => touch('sw://a'),
    'dir_opendir' => fn() => opendir('sw://a'),
    'include' => function () { W::$t = 'stream_open'; include 'sw://a'; },
];
foreach ($tests as $k => $f) {
    W::$t = $k;
    try {
        $f();
        echo "$k: no throw\n";
    } catch (Exception $e) {
        echo "$k:";
        foreach ($e->getTrace() as $fr) {
            echo " ", isset($fr['file']) ? $fr['line'] : '[internal]', " ", $fr['class'] ?? '', $fr['type'] ?? '', str_replace(__FILE__, 'F', $fr['function']);
        }
        echo "\n";
    }
    W::$t = '';
    unset($e);
}
W::$t = '';
try {
    file_exists('sv://a');
} catch (ArgumentCountError $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECT--
stream_open: [internal] W->stream_open 21 fopen 35 {closure:F:21}
stream_write: [internal] W->stream_write 22 fwrite 35 {closure:F:22}
stream_close: [internal] W->stream_close 23 fclose 35 {closure:F:23}
url_stat: [internal] W->url_stat 24 file_exists 35 {closure:F:24}
unlink: [internal] W->unlink 25 unlink 35 {closure:F:25}
rename: [internal] W->rename 26 rename 35 {closure:F:26}
mkdir: [internal] W->mkdir 27 mkdir 35 {closure:F:27}
stream_metadata: [internal] W->stream_metadata 28 touch 35 {closure:F:28}
dir_opendir: [internal] W->dir_opendir 29 opendir 35 {closure:F:29}
include: 30 W->stream_open 30 include 35 {closure:F:30}
Too few arguments to function V::url_stat(), 2 passed and exactly 3 expected
