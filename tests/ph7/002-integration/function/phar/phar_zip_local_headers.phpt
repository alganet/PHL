--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A zip phar reads no local header for a directory entry and never asks a file's local header for its signature
--EXTENSIONS--
phar
--FILE--
<?php
$d = __DIR__ . '/phar_zip_local_headers.d';
@mkdir($d);
function cd($name, $off, $size, $crc) {
    return "PK\1\2" . pack('vvvvvvVVVvvvvvVV', 20, 20, 0, 0, 0, 0x21, $crc, $size, $size, strlen($name), 0, 0, 0, 0, 0, $off) . $name;
}
function local($name, $body, $sig = "PK\3\4") {
    return $sig . pack('vvvvvVVVvv', 20, 0, 0, 0, 0x21, crc32($body), strlen($body), strlen($body), strlen($name), 0) . $name . $body;
}
function eocd($n, $cdlen, $cdoff) {
    return "PK\5\6" . pack('vvvvVVv', 0, 0, $n, $n, $cdlen, $cdoff, 0);
}
function zip(array $locals, array $cds) {
    $l = implode('', $locals); $c = implode('', $cds);
    return $l . $c . eocd(count($cds), strlen($c), strlen($l));
}
function open($label, $bytes) {
    global $d;
    static $n = 0;
    $f = "$d/z" . ++$n . ".zip";
    file_put_contents($f, $bytes);
    try {
        $p = new PharData($f);
        $names = [];
        foreach (new RecursiveIteratorIterator($p, RecursiveIteratorIterator::SELF_FIRST) as $k => $v) {
            $names[] = substr($k, strlen("phar://$f")) . ($v->isDir() ? '' : '=' . $v->getContent());
        }
        echo "$label: ", count($p), ' [', implode(' ', $names), "]\n";
    } catch (Exception $e) {
        echo "$label: ", get_class($e), ': ', str_replace([$d, strtr($d, '/', '\\'), strtr($d, '\\', '/')], 'D', $e->getMessage()), "\n";
    }
}
$a = local('a.txt', 'A');
open('dir entry, local header nowhere', zip([$a], [cd('a.txt', 0, 1, crc32('A')), cd('sub/', 0x7fffffff, 0, 0)]));
open('lone slash entry', zip([$a], [cd('a.txt', 0, 1, crc32('A')), cd('/', 0x7fffffff, 0, 0)]));
open('second local without signature', zip([$a, local('b.txt', 'B', 'XXXX')],
    [cd('a.txt', 0, 1, crc32('A')), cd('b.txt', strlen($a), 1, crc32('B'))]));
open('file local header nowhere', zip([$a], [cd('a.txt', 0x7fffffff, 1, crc32('A'))]));
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
dir entry, local header nowhere: 2 [/a.txt=A /sub]
lone slash entry: 2 [/a.txt=A]
second local without signature: 2 [/a.txt=A /b.txt=B]
file local header nowhere: UnexpectedValueException: phar error: phar error: internal corruption (cannot read local file header) in zip-based phar "D/z4.zip"
