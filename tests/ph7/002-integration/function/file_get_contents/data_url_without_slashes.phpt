--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A data: URL written without slashes reaches the data wrapper, as RFC 2397 writes it
--DESCRIPTION--
php's wrapper lookup wants `scheme://`, with one exception: a name starting
with exactly `data:` (lowercase) goes to the data wrapper as if it were
`data://`. PHL took `data:,abc` for a file name.
--FILE--
<?php
set_error_handler(function ($n, $m) { echo "W: $m\n"; return true; });
foreach (['data:,abc', 'data:text/plain,abc', 'data:;base64,YWJj',
          'data:text/plain;charset=utf-8,hi%20there', 'data://,abc',
          // Exactly `data:`: any other case is a file name.
          'DATA:,abc', 'Data:,x',
          // The data wrapper's own refusal.
          'data:', 'data:abc'] as $u) {
    echo $u, " => ", var_export(file_get_contents($u), true), "\n";
    $f = fopen($u, 'r');
    if ($f) {
        $m = stream_get_meta_data($f);
        unset($m['timed_out'], $m['blocked'], $m['eof'], $m['unread_bytes']);
        echo "  ", json_encode($m), "\n";
    }
}
$u = 'data:,hello';
$rows = [
    'file'          => fn() => file($u),
    'copy'          => function () use ($u) { $t = sys_get_temp_dir() . '/phl_dataurl_' . getmypid(); $r = copy($u, $t) ? file_get_contents($t) : false; @unlink($t); return $r; },
    'md5_file'      => fn() => md5_file($u),
    'readfile'      => function () use ($u) { ob_start(); $r = readfile($u); return [ob_get_clean(), $r]; },
    'SplFileObject' => fn() => (new SplFileObject($u))->fgets(),
    'offset'        => fn() => file_get_contents($u, false, null, 2, 2),
    'fstat size'    => fn() => fstat(fopen($u, 'r'))['size'] ?? null,
    'getimagesize'  => fn() => getimagesize('data:image/gif;base64,R0lGODlhAQABAAAAACw=')[3],
    'simplexml'     => fn() => (string)simplexml_load_file('data:,<a>x</a>'),
    'DOMDocument'   => function () { $d = new DOMDocument(); $d->load('data:,<a>y</a>'); return $d->documentElement->textContent; },
    // The wrapper writes nothing and stats nothing.
    'fopen w'       => fn() => fopen($u, 'w'),
    'is_file'       => fn() => is_file($u),
    'file_exists'   => fn() => file_exists($u),
    'stream_is_local' => fn() => stream_is_local($u),
];
foreach ($rows as $k => $fn) {
    echo "$k: ";
    try {
        echo json_encode($fn()), "\n";
    } catch (Throwable $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
data:,abc => 'abc'
  {"base64":false,"wrapper_type":"RFC2397","stream_type":"RFC2397","mode":"r","seekable":true,"uri":"data:,abc"}
data:text/plain,abc => 'abc'
  {"mediatype":"text\/plain","base64":false,"wrapper_type":"RFC2397","stream_type":"RFC2397","mode":"r","seekable":true,"uri":"data:text\/plain,abc"}
data:;base64,YWJj => 'abc'
  {"base64":true,"wrapper_type":"RFC2397","stream_type":"RFC2397","mode":"r","seekable":true,"uri":"data:;base64,YWJj"}
data:text/plain;charset=utf-8,hi%20there => 'hi there'
  {"mediatype":"text\/plain","charset":"utf-8","base64":false,"wrapper_type":"RFC2397","stream_type":"RFC2397","mode":"r","seekable":true,"uri":"data:text\/plain;charset=utf-8,hi%20there"}
data://,abc => 'abc'
  {"base64":false,"wrapper_type":"RFC2397","stream_type":"RFC2397","mode":"r","seekable":true,"uri":"data:\/\/,abc"}
DATA:,abc => W: file_get_contents(DATA:,abc): Failed to open stream: No such file or directory
false
W: fopen(DATA:,abc): Failed to open stream: No such file or directory
Data:,x => W: file_get_contents(Data:,x): Failed to open stream: No such file or directory
false
W: fopen(Data:,x): Failed to open stream: No such file or directory
data: => W: file_get_contents(data:): Failed to open stream: rfc2397: no comma in URL
false
W: fopen(data:): Failed to open stream: rfc2397: no comma in URL
data:abc => W: file_get_contents(data:abc): Failed to open stream: rfc2397: no comma in URL
false
W: fopen(data:abc): Failed to open stream: rfc2397: no comma in URL
file: ["hello"]
copy: "hello"
md5_file: "5d41402abc4b2a76b9719d911017c592"
readfile: ["hello",5]
SplFileObject: "hello"
offset: "ll"
fstat size: 5
getimagesize: "width=\"1\" height=\"1\""
simplexml: "x"
DOMDocument: "y"
fopen w: 
is_file: false
file_exists: false
stream_is_local: false
