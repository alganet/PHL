--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
open_basedir: a phar:// url warns once per name php's splitter stats, in the walk's order
--DESCRIPTION--
php splits `phar://<archive>/<entry>` by trying every dot of the path as an
archive extension that runs to the next `/`, and stats the name up to it; under
open_basedir each refused stat is a warning naming the running function, until
a candidate names a file. A name inside the list is stated in silence, and an
archive already open, or one the walk finds first, stops it. Here the refused
names were skipped without a word.
--EXTENSIONS--
phar
--FILE--
<?php
$D = __DIR__ . '/open_basedir_phar_url_walk.d';
@mkdir($D); @mkdir("$D/in"); @mkdir("$D/out"); @mkdir("$D/my.dir");
/* a one-entry ustar archive, written by hand so that no archive is open yet */
function tar_of($name, $data) {
    $h = str_pad($name, 100, "\0") . "0000644\0" . "0000000\0" . "0000000\0"
       . sprintf("%011o\0", strlen($data)) . sprintf("%011o\0", 0) . str_repeat(' ', 8) . '0'
       . str_repeat("\0", 100) . "ustar\0" . "00";
    $h = str_pad($h, 512, "\0");
    $sum = 0;
    for ($i = 0; $i < 512; $i++) { $sum += ord($h[$i]); }
    $h = substr_replace($h, sprintf("%06o\0 ", $sum), 148, 8);
    return $h . str_pad($data, (int)ceil(strlen($data) / 512) * 512, "\0") . str_repeat("\0", 1024);
}
foreach (["$D/out/a.tar", "$D/my.dir/c.tar", "$D/in/b.tar", "$D/in/z.tar"] as $f) {
    file_put_contents($f, tar_of('x.txt', basename($f)));
}
$N = str_replace('\\', '/', $D);
$norm = fn($s) => str_replace($N, 'D', str_replace('\\', '/', (string)$s));
set_error_handler(function ($n, $s) use ($norm) {
    /* (a dotted directory ABOVE the test's own is a candidate too: not ours to pin) */
    if (preg_match('/File\((.*?)\) is not within/', $s, $m) && strpos($norm($m[1]), 'D') !== 0) { return true; }
    echo "  W: ", $norm($s), "\n"; return true;
});
$z = new PharData("$D/in/z.tar");   /* open before the restriction */
ini_set('open_basedir', "$D/in");
$calls = [
    'outside' => fn() => file_get_contents("phar://$D/out/a.tar/x.txt"),
    'dotted directory' => fn() => file_get_contents("phar://$D/my.dir/c.tar/x.txt"),
    'no entry' => fn() => file_get_contents("phar://$D/out/a.tar"),
    'file_exists' => fn() => file_exists("phar://$D/out/a.tar/x.txt"),
    'is_dir' => fn() => is_dir("phar://$D/out/a.tar"),
    'fopen' => fn() => fopen("phar://$D/out/a.tar/x.txt", 'r'),
    'inside' => fn() => file_get_contents("phar://$D/in/b.tar/x.txt"),
    'inside, missing archive' => fn() => file_get_contents("phar://$D/in/nope.tar/x.txt"),
    'already open' => fn() => file_get_contents("phar://$D/in/z.tar/x.txt"),
];
foreach ($calls as $name => $f) {
    echo "$name:\n";
    try {
        $r = $f();
        echo "  = ", is_object($r) ? get_class($r) : (is_resource($r) ? 'resource' : var_export($r, true)), "\n";
    } catch (Throwable $e) {
        echo "  ", get_class($e), ": ", $norm($e->getMessage()), "\n";
    }
}
?>
--CLEAN--
<?php
$D = __DIR__ . "/open_basedir_phar_url_walk.d";
$w = function ($p) use (&$w) { if (is_dir($p) && !is_link($p)) { foreach (scandir($p) as $e) { if ($e !== "." && $e !== "..") { $w("$p/$e"); } } rmdir($p); } elseif (file_exists($p) || is_link($p)) { unlink($p); } };
$w($D);
?>
--EXPECT--
outside:
  W: file_get_contents(): open_basedir restriction in effect. File(D) is not within the allowed path(s): (D/in)
  W: file_get_contents(): open_basedir restriction in effect. File(D/out/a.tar) is not within the allowed path(s): (D/in)
  W: file_get_contents(): open_basedir restriction in effect. File(D/out/a.tar/x.txt) is not within the allowed path(s): (D/in)
  W: file_get_contents(phar://D/out/a.tar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/out/a.tar/x.txt"
  = false
dotted directory:
  W: file_get_contents(): open_basedir restriction in effect. File(D) is not within the allowed path(s): (D/in)
  W: file_get_contents(): open_basedir restriction in effect. File(D/my.dir) is not within the allowed path(s): (D/in)
  W: file_get_contents(): open_basedir restriction in effect. File(D/my.dir/c.tar) is not within the allowed path(s): (D/in)
  W: file_get_contents(): open_basedir restriction in effect. File(D/my.dir/c.tar/x.txt) is not within the allowed path(s): (D/in)
  W: file_get_contents(phar://D/my.dir/c.tar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/my.dir/c.tar/x.txt"
  = false
no entry:
  W: file_get_contents(): open_basedir restriction in effect. File(D) is not within the allowed path(s): (D/in)
  W: file_get_contents(): open_basedir restriction in effect. File(D/out/a.tar) is not within the allowed path(s): (D/in)
  W: file_get_contents(phar://D/out/a.tar): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/out/a.tar"
  = false
file_exists:
  W: file_exists(): open_basedir restriction in effect. File(D) is not within the allowed path(s): (D/in)
  W: file_exists(): open_basedir restriction in effect. File(D/out/a.tar) is not within the allowed path(s): (D/in)
  W: file_exists(): open_basedir restriction in effect. File(D/out/a.tar/x.txt) is not within the allowed path(s): (D/in)
  = false
is_dir:
  W: is_dir(): open_basedir restriction in effect. File(D) is not within the allowed path(s): (D/in)
  W: is_dir(): open_basedir restriction in effect. File(D/out/a.tar) is not within the allowed path(s): (D/in)
  = false
fopen:
  W: fopen(): open_basedir restriction in effect. File(D) is not within the allowed path(s): (D/in)
  W: fopen(): open_basedir restriction in effect. File(D/out/a.tar) is not within the allowed path(s): (D/in)
  W: fopen(): open_basedir restriction in effect. File(D/out/a.tar/x.txt) is not within the allowed path(s): (D/in)
  W: fopen(phar://D/out/a.tar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/out/a.tar/x.txt"
  = false
inside:
  W: file_get_contents(): open_basedir restriction in effect. File(D) is not within the allowed path(s): (D/in)
  = 'b.tar'
inside, missing archive:
  W: file_get_contents(): open_basedir restriction in effect. File(D) is not within the allowed path(s): (D/in)
  W: file_get_contents(phar://D/in/nope.tar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/in/nope.tar/x.txt"
  = false
already open:
  = 'z.tar'
